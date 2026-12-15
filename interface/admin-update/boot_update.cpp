/**
 * @file boot_update.cpp
 * @brief Bounded verification and isolated staging of scripts/build/boot_archive.py output.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-update/boot_update.hpp"

#include "core/text/hex_text.hpp"
#include "interface/admin-update/boot_trial.hpp"

#include "interface/admin-disks/disk_reasons.hpp"
#include "interface/admin-kernel/arm_boost.hpp"
#include "interface/admin-kernel/config_lines.hpp"
#include "interface/admin-kernel/kernel_place.hpp"
#include "interface/admin-kernel/prefix_switch.hpp"
#include "interface/admin-update/release_update.hpp"

#include <algorithm>
#include <array>
#include <string>
#include <utility>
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

  /// @brief Consume the next fragment. @param piece Received bytes. @return Whether to continue.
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

/** @brief Separate supported display settings from the boot directives.
 * @param config Normalized configuration. @return Everything except numeric display settings. */
std::string WithoutDisplay(std::string_view config) {
  std::string result;
  EachConfigLine(config, [&](ConfigLine line) {
    constexpr std::array keys{"hdmi_safe", "hdmi_drive", "hdmi_mode", "hdmi_group", "hdmi_force_hotplug", "config_hdmi_boost", "scaling_kernel",
                              "disable_overscan", "sdtv_mode", "hdmi_group:1", "hdmi_mode:1", "hdmi_force_hotplug:1"};
    const auto equals = line.text.find('=');
    if (equals != std::string_view::npos && equals + 1 < line.text.size() && line.text.find_first_not_of("0123456789", equals + 1) == std::string_view::npos &&
        std::ranges::find(keys, line.text.substr(0, equals)) != keys.end()) {
      return false;
    }
    result.append(line.text);
    result.push_back('\n');
    return false;
  });
  return result;
}

/** @brief Recognize the two shipped single-partition profiles, independent of comments and boost.
 * @param config Prefix-normalized configuration. @return True only for the original or CM4-enabled template. */
bool ClassicStock(std::string config) {
  if (const auto edit = ArmBoostLineEdit(config, true)) {
    config.replace(edit->offset, edit->bytes.size(), edit->bytes);
  }
  constexpr std::string_view stock = "3c6c3be43a565a732f185537b040a42c5a0d37d902dee1d8445c2ee1dd30a55d";
  constexpr std::string_view cm4 = "20675e61cd305185d4e280c9513e4b503643fb2c4f91e1308cd4315a7582786f";
  crypto::Sha256 hash;
  Hash(hash, BootDirectives(config));
  std::string hex(stock.size(), '0');
  return WriteHex(hash.Finish(), hex) && (hex == stock || hex == cm4);
}

/// The CM4 USB host setting ends at the Pi 5 section. Never remove it during an update.
constexpr std::string_view kCm4Host = "\n[cm4]\notg_mode=1\n[pi5]\n";

/** @brief Locate a numeric boot delay. @param config Full selector or directives.
 * @return Position and digits, or an empty line if absent. */
ConfigLine BootDelay(std::string_view config) {
  constexpr std::string_view key = "boot_delay=";
  ConfigLine result;
  EachConfigLine(config, [&](ConfigLine line) {
    if (!line.text.starts_with(key)) {
      return false;
    }
    const auto digits = line.text.substr(key.size());
    if (digits.find_first_not_of("0123456789") == std::string_view::npos) {
      result = {.start = line.start + key.size(), .text = digits};
    }
    return true;
  });
  return result;
}

/** @brief Carry numeric display edits across the CM4 addition and a signed change of boot delay.
 * @param local Prefix-normalized file including the user's comments and settings.
 * @param target Release directives without display settings and with the installed ARM boost.
 * @param managed Whether the installed directives still match the saved generation.
 * @return Updated file only if every other non-display line matches in order and section. */
std::optional<std::string> WithLocalDisplay(std::string local, std::string_view target, bool managed) {
  if (target.find(kCm4Host) != std::string_view::npos && BootDirectives(local).find("\n[cm4]\n") == std::string::npos) {
    std::size_t section = std::string::npos;
    EachConfigLine(local, [&](ConfigLine line) {
      if (line.text != "[pi5]") {
        return false;
      }
      section = line.start;
      return true;
    });
    if (section != std::string::npos) {
      local.insert(section, "[cm4]\notg_mode=1\n");
    }
  }
  const auto original = BootDelay(local);
  const auto next = BootDelay(target);
  if (!original.text.empty() && (managed || original.text == "0") && !next.text.empty()) {
    local.replace(original.start, original.text.size(), next.text);
  }
  if (WithoutDisplay(BootDirectives(local)) != target) {
    return std::nullopt;
  }
  return local;
}

/** @brief Whether both kernel slots need a copy. @param name Inventory name. @return True for trees and overlays. */
bool SlotFile(std::string_view name) {
  return name.ends_with(".dtb") || name.ends_with(".dtbo");
}

/** @brief Check both slots under the current selector. @param card Mounted volume. @param files Inventory.
 * @param base Absolute generation directory, or the classic root. @return True when no firmware write is needed. */
bool Unchanged(DiskStore &card, const Inventory &files, const std::string &base) {
  std::vector<char> buffer(kKernelBlockBytes);
  for (std::size_t i = 0; i < kMembers.size(); ++i) {
    const std::string name{kMembers.at(i)};
    if (name == kConfig) {
      continue;
    }
    const bool paired = base != "/" && SlotFile(name);
    if (!Matches(card, base + (paired ? "a/" : "") + name, files, i, buffer) ||
        ((paired || name.ends_with(".dtb")) && !Matches(card, base + (paired ? "b/" : "kernel/") + name, files, i, buffer))) {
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

  /// @brief Consume the next fragment. @param piece Received bytes. @return Whether to continue.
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
  const std::string folder{BootFolder(original)};
  if (!folder.empty()) {
    local.erase(0, local.find('\n', local.find('\n') + 1) + 1);
    const auto stub = local.find("armstub=" + folder);
    const auto line = "os_prefix=" + folder + "a/";
    const auto where = local.find(line);
    if (stub == std::string::npos || where == std::string::npos) {
      return Failed(kReasonBootSwitchUnavailable);
    }
    local.replace(where, line.size(), kPrefixLineOff);
    local.erase(stub + std::string_view{"armstub="}.size(), folder.size());
  }
  const auto installed = BootDirectives(local);
  const auto target = BootDirectives(files.config);
  if (isolated != nullptr && isolated->Activates() && installed != target) {
    const auto required = WithoutDisplay(target);
    if (WithoutDisplay(installed).find(kCm4Host) != std::string::npos && required.find(kCm4Host) == std::string::npos) {
      return Failed(kReasonBootSwitchUnavailable, kConfig);
    }
    if (!ClassicStock(local)) {
      const auto prior = folder.empty() ? std::string{} : Settings(*card, "/" + folder + "config.txt");
      const bool managed = prior.find('\0') == std::string::npos && installed == BootDirectives(prior);
      if (auto merged = WithLocalDisplay(managed ? prior : local, required, managed)) {
        files.config = std::move(*merged);
      } else if (!managed) {
        return Failed(kReasonBootSwitchUnavailable, kConfig);
      }
    }
  }
  if (installed == BootDirectives(files.config) && Unchanged(*card, files, "/" + folder)) {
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
  if (isolated->Activates()) {
    needed += files.config.size() * 3 + command.size() + kConfigBytesMax;
  }
  if (local != files.config) {
    needed += original.size();
  }
  for (std::size_t i = 0; i < kMembers.size(); ++i) {
    needed += files.sizes.at(i) * ((isolated->Activates() ? SlotFile(kMembers.at(i)) : kMembers.at(i).ends_with(".dtb")) ? 2 : 1);
  }
  if (*free < needed) {
    auto failure = Failed(kReasonNoRoom);
    failure.with_room = true;
    failure.free = *free;
    failure.needed = needed;
    return failure;
  }
  if (!isolated->Begin()) {
    return Failed(isolated->Activates() ? kReasonBootSwitchUnavailable : kReasonCannotCopy);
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
  if (!isolated->Activates()) {
    return Failed(kReasonBootSwitchUnavailable);
  }
  if (isolated->Publish({.original = original, .config = files.config, .command = command, .version = release.version})) {
    return {};
  }
  record.undone = isolated->Discard();
  return record.undone ? Failed(kReasonBootSwitchUnavailable) : Failed("setup.boot-cleanup-failed");
}

namespace {
constexpr std::string_view kTrialPath = "/tryboot.txt";  ///< One-shot Raspberry Pi selector.
constexpr std::string_view kCommand = "/cmdline.txt";    ///< Shared local settings.
constexpr std::string_view kTrialKey = "pvtrial=";       ///< Present only in the candidate's command line.
constexpr std::string_view kOverlay = "overlays/bcm2712d0.dtbo";  ///< The overlay paired with both kernels.
constexpr std::string_view kReadme = "Previously boot overlays\n"; ///< Enables prefixed overlay lookup.

/** @brief Bind a trial command to the verified set. @param token Expected hash. @param local Local command.
 * @return Trial command line. */
std::string TrialCommand(std::string_view token, std::string_view local) {
  return std::string{kTrialKey} + std::string{token} + " " + std::string{local};
}

/** @brief Select the trial's private command file. @param config Final selector. @param root Private directory.
 * @return Alternate initial config. */
std::string TrialSelector(std::string config, const std::string &root) {
  const auto pos = config.find("cmdline=/cmdline.txt");
  if (pos == std::string::npos) {
    return {};
  }
  config.replace(pos, std::string_view{"cmdline=/cmdline.txt"}.size(), "cmdline=" + root + "trial.txt");
  return config + "\n" + std::string{kTrialMarker};
}
}  // namespace

bool BootTrial::Add(const std::string &path, bool directory) {
  if (!Create(path, directory)) {
    return false;
  }
  m_owned.push_back(path);
  return true;
}

bool BootTrial::Begin() {
  if (!Supported() || !m_owned.empty()) {
    return false;
  }
  for (const std::string_view name : {"/autoboot.txt", "/boot.img", "/tryboot.img", "/tryboot.txt"}) {
    if (Missing(name) != true) {
      return false;
    }
  }
  constexpr unsigned limit = 1000000;
  constexpr unsigned maxGenerations = 64;
  for (unsigned index = 1; index <= maxGenerations; ++index) {
    const auto path = "/pv" + std::to_string(limit + index).substr(1);
    const auto available = Missing(path);
    if (!available) {
      return false;
    }
    if (!*available) {
      continue;
    }
    if (!Add(path, true)) {
      return false;
    }
    m_root = path + "/";
    return true;
  }
  return false;
}

bool BootTrial::Open(std::string_view name) {
  if (m_owned.size() == 1) {
    for (const auto *subdir : {"a", "b", "a/overlays", "b/overlays"}) {
      if (!Add(m_root + subdir, true)) {
        return false;
      }
    }
  }
  return Add(m_root + (SlotFile(name) || name == m_kernel ? "a/" : "") + std::string{name});
}

std::optional<crypto::Sha256Digest> BootTrial::Digest(std::string_view path) {
  const auto size = m_card.FileBytes(path);
  if (!size || !*size || *size > std::max<std::uint64_t>(kKernelBytesMax, kBootArchiveBytesMax)) {
    return std::nullopt;
  }
  std::vector<char> buffer(kKernelBlockBytes);
  crypto::Sha256 hash;
  for (std::uint64_t offset = 0; offset < *size;) {
    const auto part = std::span{buffer}.first(std::min<std::uint64_t>(*size - offset, buffer.size()));
    if (!m_card.ReadAt(path, offset, part)) {
      return std::nullopt;
    }
    Hash(hash, part);
    offset += part.size();
  }
  return hash.Finish();
}

std::optional<crypto::Sha256Digest> BootTrial::ReadBack() {
  return Close() ? Digest(m_owned.back()) : std::nullopt;
}

std::optional<crypto::Sha256Digest> BootTrial::MirrorTree(std::string_view name) {
  const auto source = m_root + "a/" + std::string{name};
  const auto size = m_card.FileBytes(source);
  if (!size || !*size || *size > kBootArchiveBytesMax || !Add(m_root + "b/" + std::string{name})) {
    return std::nullopt;
  }
  std::vector<char> buffer(kKernelBlockBytes);
  for (std::uint64_t offset = 0; offset < *size;) {
    const auto part = std::span{buffer}.first(std::min<std::uint64_t>(*size - offset, buffer.size()));
    if (!m_card.ReadAt(source, offset, part) || !Write(part)) {
      return std::nullopt;
    }
    offset += part.size();
  }
  return ReadBack();
}

bool BootTrial::Save(const std::string &path, std::string_view text) {
  crypto::Sha256 hash;
  Hash(hash, text);
  return !text.empty() && text.size() <= kConfigBytesMax && Add(path) && Write(text) && ReadBack() == hash.Finish();
}

bool BootTrial::Discard() {
  m_ticket.clear();
  bool clean = Close();
  while (!m_owned.empty()) {
    clean = Remove(m_owned.back()) && clean;
    m_owned.pop_back();
  }
  return clean;
}

std::string BootTrial::Ticket() {
  crypto::Sha256 hash;
  const auto include = [&](std::string_view path) {
    const auto digest = Digest(path);
    if (!digest) {
      return false;
    }
    hash.Update(*digest);
    return true;
  };
  if (!include(kConfigPath) || !include(kCommand) || !include(m_root + "version.txt") || !include(m_root + "next.txt") ||
      !include(m_root + "a/" + m_kernel) || !include(m_root + "a/overlays/README") || !include(m_root + "b/overlays/README")) {
    return {};
  }
  for (const auto member : kMembers) {
    const std::string name{member};
    if (!include(m_root + (SlotFile(name) ? "a/" : "") + name) || (SlotFile(name) && !include(m_root + "b/" + name))) {
      return {};
    }
  }
  std::string result(crypto::kSha256Bytes * kHexDigitsPerByte, '0');
  return WriteHex(hash.Finish(), result) ? result : std::string{};
}

bool BootTrial::FirmwareMatches() {
  if (m_kernel == "previously-pi5.img") {
    return true;
  }
  constexpr std::size_t hashLength = 40;
  const auto running = FirmwareHash();
  const auto path = m_root + "start4.elf";
  const auto size = m_card.FileBytes(path);
  if (running.size() != hashLength || !size || *size > kBootArchiveBytesMax) {
    return false;
  }
  const auto marker = "VC_BUILD_ID_VERSION: " + running + " ";
  std::string buffer(kKernelBlockBytes, '\0');
  std::size_t overlap = 0;
  for (std::uint64_t offset = 0; offset < *size;) {
    const auto count = std::min<std::uint64_t>(*size - offset, buffer.size() - overlap);
    if (!m_card.ReadAt(path, offset, std::span{buffer}.subspan(overlap, count))) {
      return false;
    }
    const auto data = std::string_view{buffer}.substr(0, overlap + count);
    if (data.find(marker) != std::string_view::npos) {
      return true;
    }
    overlap = std::min(marker.size(), data.size());
    const auto tail = std::string{data.substr(data.size() - overlap)};
    std::ranges::copy(tail, buffer.begin());
    offset += count;
  }
  return false;
}

bool BootTrial::Valid(std::string_view token) {
  const auto config = Settings(m_card, m_root + "next.txt");
  const auto command = Settings(m_card, kCommand);
  return !token.empty() && !command.empty() && CardConfigReady(config) && "/" + std::string{BootFolder(config)} == m_root &&
         Settings(m_card, kTrialPath) == TrialSelector(config, m_root) && Settings(m_card, m_root + "trial.txt") == TrialCommand(token, command) &&
         Ticket() == token;
}

bool BootTrial::Publish(const BootSettings &settings) {
  const std::string folder = m_root.substr(1);
  std::string selector{settings.config};
  const auto prefix = selector.find(kPrefixLineOff);
  const auto stub = selector.find("armstub=armstub8-rpi4.bin");
  if (prefix == std::string::npos || stub == std::string::npos || stub >= prefix || settings.command.find(kTrialKey) != std::string_view::npos ||
      settings.command.find('\0') != std::string_view::npos || Settings(m_card, kConfigPath) != settings.original || Settings(m_card, kCommand) != settings.command) {
    return false;
  }
  selector.replace(prefix, kPrefixLineOff.size(), "os_prefix=" + folder + "a/");
  selector.insert(stub + std::string_view{"armstub="}.size(), folder);
  selector.insert(0, "start_file=" + folder + "start4.elf\nfixup_file=" + folder + "fixup4.dat\n");
  // Keep the existing FAT entry and allocation even if a later write fails.
  selector = BootDirectives(selector);
  if (selector.size() > settings.original.size() || !Save(m_root + "previous.txt", settings.original)) {
    return false;
  }
  selector.resize(settings.original.size(), '\n');
  const auto overlay = Digest(m_root + "a/" + std::string{kOverlay});
  if (!CardConfigReady(selector) || !overlay || MirrorTree(kOverlay) != overlay || !Save(m_root + "a/overlays/README", kReadme) ||
      !Save(m_root + "b/overlays/README", kReadme) || !Save(m_root + "next.txt", selector) || !Save(m_root + "version.txt", settings.version)) {
    return false;
  }
  m_ticket = Ticket();
  return Pending() && Save(m_root + "trial.txt", TrialCommand(m_ticket, settings.command)) &&
         Save(std::string{kTrialPath}, TrialSelector(selector, m_root));
}

bool BootTrial::Arm() {
  return Supported() && Valid(m_ticket) && RequestTrial();
}

TrialResult BootTrial::Confirm(std::string_view token, std::string_view version, bool trial) {
  const auto alternate = Settings(m_card, kTrialPath);
  const auto folder = BootFolder(alternate);
  if (folder.empty() || !alternate.ends_with(kTrialMarker) || !Supported()) {
    return TrialResult::Ordinary;
  }
  m_root = "/" + std::string{folder};
  const auto selector = Settings(m_card, m_root + "next.txt");
  const auto original = Settings(m_card, kConfigPath);
  if (original.empty() || BootFolder(original) == folder || alternate != TrialSelector(selector, m_root)) {
    return TrialResult::Ordinary;
  }
  const bool valid = trial && !version.empty() && Settings(m_card, m_root + "version.txt") == version && Valid(token) && FirmwareMatches();
  // An unsuccessful one-shot boot leaves its receipt for the fallback kernel to report.
  if (!trial) {
    static_cast<void>(Move(kTrialPath, m_root + "tried.txt"));
    return TrialResult::Reverted;
  }
  if (!valid || Settings(m_card, m_root + "previous.txt") != original || selector.size() != original.size() ||
      !Move(kTrialPath, m_root + "tried.txt")) {
    return TrialResult::Reverted;
  }
  if (Select(selector) && Settings(m_card, kConfigPath) == selector) {
    return TrialResult::Promoted;
  }
  if (Settings(m_card, kConfigPath) != original) {
    static_cast<void>(Select(original));
  }
  if (Settings(m_card, kConfigPath) != original) {
    return TrialResult::Repair;
  }
  static_cast<void>(Move(m_root + "tried.txt", kTrialPath));
  return TrialResult::Reverted;
}

}  // namespace prvsly::admin
