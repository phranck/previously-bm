/**
 * @file boot_update.cpp
 * @brief Bounded verification and isolated staging of scripts/build/boot_archive.py output.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-update/boot_update.hpp"

#include "interface/admin-disks/disk_reasons.hpp"
#include "interface/admin-kernel/arm_boost.hpp"
#include "interface/admin-kernel/config_lines.hpp"
#include "interface/admin-kernel/kernel_place.hpp"
#include "interface/admin-kernel/prefix_switch.hpp"
#include "interface/admin-update/release_update.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace prvsly::admin {
namespace {

/// Exact sorted inventory. No path from the wire is ever used to open a file.
constexpr std::array<std::string_view, 14> kMembers{
    "COPYING.linux", "LICENCE.broadcom", "LICENSE.txt", "armstub8-rpi4.bin", "bcm2711-rpi-4-b.dtb", "bcm2711-rpi-400.dtb",
    "bcm2711-rpi-cm4.dtb", "bcm2712-rpi-5-b.dtb", "bcm2712-rpi-500.dtb", "bcm2712d0-rpi-5-b.dtb", "config.txt", "fixup4.dat",
    "overlays/bcm2712d0.dtbo", "start4.elf"};
constexpr std::string_view kConfig = "config.txt";  ///< Stock configuration in the archive.
constexpr std::size_t kBlock = 512;                 ///< USTAR block size.
constexpr std::size_t kRecord = 20 * kBlock;        ///< Python tarfile pads the end to this boundary.
constexpr std::size_t kModeOffset = 100;            ///< Permission field.
constexpr std::size_t kUidOffset = 108;             ///< Numeric owner.
constexpr std::size_t kGidOffset = 116;             ///< Numeric group.
constexpr std::size_t kTimeOffset = 136;            ///< Modification time.
constexpr std::size_t kVersionOffset = 263;         ///< USTAR revision.
constexpr std::size_t kSizeDigits = 11;             ///< Octal digits before the size terminator.
constexpr std::size_t kChecksumDigits = 6;          ///< Octal digits before the checksum terminator.
constexpr std::uint64_t kOctalBase = 8;             ///< USTAR number base.
constexpr std::size_t kSizeOffset = 124;            ///< Eleven octal digits followed by a NUL.
constexpr std::size_t kChecksumOffset = 148;        ///< Six octal digits, NUL, space.
constexpr std::size_t kTypeOffset = 156;            ///< Only regular files.
constexpr std::size_t kMagicOffset = 257;           ///< USTAR magic and version.
using Block = std::array<std::uint8_t, kBlock>;      ///< One complete header or data block.
using Bytes = std::span<const std::uint8_t>;        ///< Binary download bytes.

/** @brief A view of binary data for file I/O. @param data Bytes. @return The same storage. */
std::span<const char> Characters(Bytes data) {
  return {reinterpret_cast<const char *>(data.data()), data.size()};  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): binary file data
}

/** @brief Add a file block to a digest. @param hash Running digest. @param data File bytes. */
void Hash(crypto::Sha256 &hash, std::span<const char> data) {
  hash.Update({reinterpret_cast<const std::uint8_t *>(data.data()), data.size()});  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): binary file data
}

/** @brief Read canonical octal. @param digits Fixed-width field. @return Value or none for an invalid digit. */
std::optional<std::uint64_t> Octal(Bytes digits) {
  std::uint64_t value = 0;
  for (const auto digit : digits) {
    if (digit < '0' || digit > '7') {
      return std::nullopt;
    }
    value = value * kOctalBase + (digit - '0');
  }
  return value;
}

/**
 * @brief Accept exactly the header the release writer would emit, including all unused fields.
 * @param block Header from the network.
 * @param name Required inventory entry.
 * @return Payload size or zero on failure.
 */
std::uint64_t HeaderSize(const Block &block, std::string_view name) {
  const Bytes bytes{block};
  const auto size = Octal(bytes.subspan(kSizeOffset, kSizeDigits));
  if (!size || *size == 0 || *size > kBootArchiveBytesMax || (name == kConfig && *size > kConfigBytesMax)) {
    return 0;
  }
  Block expected{};
  std::ranges::copy(name, expected.begin());
  const auto put = [&expected](std::size_t offset, std::string_view value) {
    std::ranges::copy(value, std::span{expected}.subspan(offset).begin());
  };
  put(kModeOffset, "0000644");
  put(kUidOffset, "0000000");
  put(kGidOffset, "0000000");
  std::ranges::copy(bytes.subspan(kSizeOffset, kSizeDigits), std::span{expected}.subspan(kSizeOffset).begin());
  put(kTimeOffset, "00000000000");
  put(kChecksumOffset, "        ");
  expected.at(kTypeOffset) = '0';
  put(kMagicOffset, "ustar");
  put(kVersionOffset, "00");
  std::uint64_t checksum = 0;
  for (const auto byte : expected) {
    checksum += byte;
  }
  if (Octal(bytes.subspan(kChecksumOffset, kChecksumDigits)) != checksum) {
    return 0;
  }
  std::ranges::copy(bytes.subspan(kChecksumOffset, kChecksumDigits), std::span{expected}.subspan(kChecksumOffset).begin());
  expected.at(kChecksumOffset + kChecksumDigits) = 0;
  return block == expected ? *size : 0;
}

/** @brief Independent readback expectations from the authenticated stream. */
struct Inventory {
  std::array<crypto::Sha256Digest, kMembers.size()> digests{};  ///< One hash per member.
  std::array<std::uint64_t, kMembers.size()> sizes{};           ///< Exact lengths on the card.
  std::string config{};                                        ///< At most kConfigBytesMax.
};

/** @brief Reads one block at a time. Only a second, reverified transfer may write a scratch generation. */
class Archive final : public fetch::BodySink {
public:
  /** @brief Start a pass. @param files First pass inventory. @param target Null on the read-only pass. */
  Archive(Inventory &files, BootStage *target) : m_files(files), m_target(target) {}

  bool Take(Bytes piece) override {
    m_hash.Update(piece);
    while (!piece.empty()) {
      const auto count = std::min(piece.size(), kBlock - m_used);
      std::ranges::copy(piece.first(count), std::span{m_block}.subspan(m_used).begin());
      m_used += count;
      piece = piece.subspan(count);
      if (m_used == kBlock) {
        m_used = 0;
        if (!Consume()) {
          return false;
        }
      }
    }
    return true;
  }

  /** @brief Verify the end marker and signed digest. @param release Signed pair. @return Whether complete. */
  bool Complete(const BootRelease &release) {
    return m_used == 0 && m_index == kMembers.size() && m_padding >= 2 && m_padding < 2 + kRecord / kBlock &&
           release.archive.size % kRecord == 0 && m_hash.Finish() == release.archive_digest;
  }

  /// @brief Distinguish storage failures from invalid input. @return True for a failed file operation.
  [[nodiscard]] bool WriteFailed() const { return m_write_failed; }

private:
  bool m_write_failed = false;  ///< A scratch file failed to open, write or read back.

  /** @brief Consume a header, file block or end marker. @return False on error. */
  bool Consume() {
    if (m_index == kMembers.size()) {
      ++m_padding;
      return m_block == Block{};
    }
    const auto name = kMembers.at(m_index);
    if (m_left == 0) {
      m_left = HeaderSize(m_block, name);
      if (m_left == 0) {
        return false;
      }
      if (m_target == nullptr) {
        m_files.sizes.at(m_index) = m_left;
      } else if (m_left != m_files.sizes.at(m_index)) {
        return false;
      } else if (name != kConfig && !m_target->Open(name)) {
        m_write_failed = true;
        return false;
      }
      return true;
    }
    const auto count = std::min<std::uint64_t>(m_left, kBlock);
    const auto data = Bytes{m_block}.first(count);
    if (!std::ranges::all_of(Bytes{m_block}.subspan(count), [](auto byte) { return byte == 0; })) {
      return false;
    }
    m_member.Update(data);
    if (name == kConfig) {
      if (m_target == nullptr) {
        m_files.config.append(Characters(data).data(), count);
      }
    } else if (m_target != nullptr && !m_target->Write(Characters(data))) {
      m_write_failed = true;
      return false;
    }
    m_left -= count;
    if (m_left == 0) {
      const auto digest = m_member.Finish();
      if (m_target == nullptr) {
        m_files.digests.at(m_index) = digest;
      } else if (digest != m_files.digests.at(m_index)) {
        return false;
      } else if (name != kConfig && (m_target->ReadBack() != digest || (name.ends_with(".dtb") && m_target->MirrorTree(name) != digest))) {
        m_write_failed = true;
        return false;
      }
      ++m_index;
    }
    return true;
  }

  Inventory &m_files;             ///< First pass metadata.
  BootStage *m_target;            ///< Exclusive destination, if supplied.
  crypto::Sha256 m_hash{};        ///< Archive hash.
  crypto::Sha256 m_member{};      ///< Current member hash.
  Block m_block{};                ///< One partial block.
  std::size_t m_used = 0;         ///< Bytes buffered.
  std::size_t m_index = 0;        ///< Next expected member.
  std::uint64_t m_left = 0;       ///< Bytes left in the current member.
  std::size_t m_padding = 0;      ///< Complete zero blocks after the final member.
};

/** @brief Name the failing asset. @param reason Job reason. @param name Static filename. @return The failure. */
JobFailure Failed(std::string_view reason, std::string_view name = kBootArchiveName) {
  return JobFailure::OfValue(reason, kFailureKeyName, name);
}

/** @brief Make the same bounded request on each pass. @param file Checked asset. @return Its request. */
fetch::FetchRequest AssetRequest(const ReleaseAsset &file) {
  return {.address = file.address, .hosts = kReleaseHosts, .most_bytes = file.size, .silence_seconds = kUpdateSilenceSeconds};
}

/** @brief Read one archive pass. @param release Signed pair. @param transport HTTPS. @param files Inventory.
 * @param target Optional destination. @return Empty on success. */
JobFailure ReadArchive(const BootRelease &release, fetch::Transport &transport, Inventory &files, BootStage *target) {
  Archive archive(files, target);
  const auto result = fetch::Fetch(transport, AssetRequest(release.archive), archive);
  if (archive.WriteFailed()) {
    return Failed(kReasonCannotCopy);
  }
  if (result.outcome == fetch::FetchOutcome::kStopped) {
    return Failed(kReasonCannotUnpack);
  }
  if (result.outcome != fetch::FetchOutcome::kDone || result.bytes != release.archive.size) {
    return Failed(kReasonCannotFetch);
  }
  return archive.Complete(release) ? JobFailure{} : Failed(kReasonNotWhatWasExpected);
}

/** @brief Read a bounded settings file. @param card Mounted volume. @param path Absolute path. @return Empty on error. */
std::string Settings(DiskStore &card, std::string_view path) {
  const auto size = card.FileBytes(path);
  if (!size || *size == 0 || *size > kConfigBytesMax) {
    return {};
  }
  std::string text(*size, '\0');
  return card.ReadAt(path, 0, text) ? text : std::string{};
}

/** @brief Compare one complete file in bounded chunks. @param card Mounted volume. @param path Absolute path.
 * @param files Authenticated inventory. @param index Member. @param buffer Reusable read buffer. @return Whether identical. */
bool Matches(DiskStore &card, const std::string &path, const Inventory &files, std::size_t index, std::span<char> buffer) {
  const auto size = files.sizes.at(index);
  if (card.FileBytes(path) != size) {
    return false;
  }
  crypto::Sha256 hash;
  for (std::uint64_t offset = 0; offset < size;) {
    const auto piece = buffer.first(std::min<std::uint64_t>(buffer.size(), size - offset));
    if (!card.ReadAt(path, offset, piece)) {
      return false;
    }
    Hash(hash, piece);
    offset += piece.size();
  }
  return hash.Finish() == files.digests.at(index);
}

/**
 * @brief Ignore descriptions and line endings, retaining sections, directive order and the switch location.
 * @param config Validated configuration with the prefix turned off.
 * @return The lines that can affect this or the next boot.
 */
std::string BootDirectives(std::string_view config) {
  std::string lines;
  EachConfigLine(config, [&lines](ConfigLine line) {
    if (!line.text.empty() && (!line.text.starts_with('#') || line.text == kPrefixLineOff)) {
      lines.append(line.text);
      lines.push_back('\n');
    }
    return false;
  });
  return lines;
}

/** @brief Compare both possible kernel slots' dependencies. @param card Mounted volume. @param files Inventory.
 * @return Whether the kernel-only switch can keep the installed firmware. */
bool Unchanged(DiskStore &card, const Inventory &files) {
  std::vector<char> buffer(kKernelBlockBytes);
  for (std::size_t i = 0; i < kMembers.size(); ++i) {
    const std::string name{kMembers.at(i)};
    if (name == kConfig) {
      continue;
    }
    if (!Matches(card, "/" + name, files, i, buffer) || (name.ends_with(".dtb") && !Matches(card, "/kernel/" + name, files, i, buffer))) {
      return false;
    }
  }
  return true;
}

/** @brief A kernel streamed to the isolated target, never through the active kernel switch. */
class StagedKernel final : public fetch::BodySink {
public:
  /** @brief Bind a fresh target. @param target Isolated generation. */
  explicit StagedKernel(BootStage &target) : m_target(target) {}

  bool Take(Bytes piece) override {
    m_hash.Update(piece);
    return m_target.Write(Characters(piece));
  }

  /** @brief Check the entire download and disk. @param expected Signed digest. @return Whether both match. */
  bool Matches(const crypto::Sha256Digest &expected) { return m_hash.Finish() == expected && m_target.ReadBack() == expected; }

private:
  BootStage &m_target;     ///< Scratch generation.
  crypto::Sha256 m_hash{}; ///< Download digest.
};

/** @brief Write and verify a local setting. @param stage Scratch target. @param name Filename.
 * @param text Local bytes. @return Whether complete. */
bool WriteText(BootStage &stage, std::string_view name, std::string_view text) {
  crypto::Sha256 hash;
  Hash(hash, text);
  return stage.Open(name) && stage.Write(text) && stage.ReadBack() == hash.Finish();
}

}  // namespace

JobFailure CheckBootUpdate(const BootRelease &release, fetch::Transport &transport, DiskStore *card, BootStage *isolated, JobRecord &record) {
  record.doing = kDoingChecking;
  if (release.kernel_name != "previously-pi4.img" && release.kernel_name != "previously-pi5.img") {
    return Failed(kReasonNotWhatWasExpected);
  }
  Inventory files;
  if (const auto failure = ReadArchive(release, transport, files, nullptr); !failure.reason.empty()) {
    return failure;
  }
  if (card == nullptr || !CardConfigReady(files.config) || OsPrefixOf(files.config) || files.config.find('\0') != std::string::npos) {
    return Failed(kReasonNotWhatWasExpected);
  }
  const auto original = Settings(*card, kConfigPath);
  auto local = original;
  const auto boost = ArmBoostOf(local);
  if (!CardConfigReady(local) || local.find('\0') != std::string::npos || !boost || !ArmBoostOf(files.config)) {
    return Failed(kReasonNotWhatWasExpected, kConfig);
  }
  if (const auto prefix = PrefixLineEdit(local, false)) {
    local.replace(prefix->offset, prefix->bytes.size(), prefix->bytes);
  }
  if (const auto edit = ArmBoostLineEdit(files.config, *boost)) {
    files.config.replace(edit->offset, edit->bytes.size(), edit->bytes);
  }
  if (BootDirectives(local) == BootDirectives(files.config) && Unchanged(*card, files)) {
    return {};
  }
  if (isolated == nullptr) {
    return Failed(kReasonBootSwitchUnavailable);
  }
  const auto command = Settings(*card, "/cmdline.txt");
  const auto free = isolated->FreeBytes();
  if (command.empty() || !free || ArmBoostOf(files.config) != boost) {
    return Failed(kReasonCannotCopy);
  }
  auto needed = release.kernel.size + command.size();
  if (local != files.config) {
    needed += original.size();
  }
  for (std::size_t i = 0; i < kMembers.size(); ++i) {
    needed += files.sizes.at(i) * (kMembers.at(i).ends_with(".dtb") ? 2 : 1);
  }
  if (*free < needed) {
    auto failure = Failed(kReasonNoRoom);
    failure.with_room = true;
    failure.free = *free;
    failure.needed = needed;
    return failure;
  }
  if (!isolated->Begin()) {
    return Failed(kReasonCannotCopy);
  }
  auto failure = ReadArchive(release, transport, files, isolated);
  if (failure.reason.empty() && (!WriteText(*isolated, kConfig, files.config) || !WriteText(*isolated, "cmdline.txt", command) ||
                                 (local != files.config && !WriteText(*isolated, "local-config.txt", original)) || !isolated->Open(release.kernel_name))) {
    failure = Failed(kReasonCannotCopy);
  }
  if (failure.reason.empty()) {
    StagedKernel kernel(*isolated);
    const auto result = fetch::Fetch(transport, AssetRequest(release.kernel), kernel);
    if (result.outcome == fetch::FetchOutcome::kStopped) {
      failure = Failed(kReasonCannotCopy, release.kernel_name);
    } else if (result.outcome != fetch::FetchOutcome::kDone || result.bytes != release.kernel.size) {
      failure = Failed(kReasonCannotFetch, release.kernel_name);
    } else if (!kernel.Matches(release.kernel_digest)) {
      failure = Failed(kReasonNotWhatWasExpected, release.kernel_name);
    }
  }
  if (!failure.reason.empty()) {
    record.undone = isolated->Discard();
    return record.undone ? failure : Failed("setup.boot-cleanup-failed");
  }
  return Failed(kReasonBootSwitchUnavailable);
}

}  // namespace prvsly::admin
