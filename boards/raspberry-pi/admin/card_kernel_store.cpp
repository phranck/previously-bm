/**
 * @file card_kernel_store.cpp
 * @brief The kernel uploaded through the admin, kept on the card: see `card_kernel_store.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/card_kernel_store.hpp"

#include "boards/raspberry-pi/admin/log_source.hpp"
#include "boards/raspberry-pi/circle/clock.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "boards/raspberry-pi/storage/replaced_file.hpp"
#include "core/text/copy_text.hpp"
#include "core/text/text_line.hpp"

#include <cstddef>
#include <cstdint>

namespace prvsly {

namespace {

/// The root of the card, before a file's name: `"/"`.
constexpr std::string_view kCardRoot = "/";

/// The bytes the digest reads back at a time: `4096`, eight of the card's sectors.
constexpr std::size_t kDigestChunkBytes = 4096;

/// The digits after the point of the seconds the card took to write a new kernel, as the log gives them: `2`.
constexpr unsigned kWriteSecondsDecimals = 2;

/**
 * @brief Logs what `config.txt` names now.
 * @param files The card.
 * @param when What the line is about, such as `"At this start"`.
 */
void LogConfigPrefix(CardKernelFiles &files, std::string_view when) {
  switch (files.Prefix()) {
    case admin::PrefixState::kNone:
      LogLine(kAdminLogSource, LogNotice) << when << ", config.txt names no os_prefix";
      return;
    case admin::PrefixState::kKernelFolder:
      LogLine(kAdminLogSource, LogNotice) << when << ", config.txt names os_prefix=" << admin::kPrefixFolder;
      return;
    case admin::PrefixState::kOther:
      LogLine(kAdminLogSource, LogWarning) << when << ", config.txt names an os_prefix other than " << admin::kPrefixFolder;
      return;
    case admin::PrefixState::kUnreadable:
      break;
  }
  LogLine(kAdminLogSource, LogWarning) << when << ", config.txt cannot be read whole";
}

/**
 * @brief What a switch did, for the log.
 * @param made The switch.
 * @return Its words.
 */
std::string_view SwitchWords(admin::KernelSwitch made) {
  switch (made) {
    case admin::KernelSwitch::kNamedPrefix:
      return "put into the prefix folder, and config.txt's prefix line turned on";
    case admin::KernelSwitch::kUnnamedPrefix:
      return "put into the root, and config.txt's prefix line turned off";
    case admin::KernelSwitch::kNone:
      break;
  }
  return "not switched to";
}

/**
 * @brief Writes a path into room of its own.
 * @param folder The folder, ending in `/`.
 * @param name The file's name.
 * @param suffix What follows the name; empty for none.
 * @param out The room, `card::kPathBytes`.
 * @return A view of the path in @p out; empty if it does not fit.
 */
std::string_view PathInto(std::string_view folder, std::string_view name, std::string_view suffix, std::span<char> out) {
  TextLine line;
  line << folder << name << suffix;
  const std::size_t length = folder.size() + name.size() + suffix.size();
  if (line.View().size() != length || length >= out.size()) {
    return {};
  }
  CopyText(line.View(), out);
  return {out.data(), length};
}

/** @brief Checks that the prefix folder has each device tree the root lists. */
class DeviceTreeCheck final : public card::ListVisitor {
public:
  /**
   * @brief Looks for one entry of the root in the prefix folder, if it is a device tree.
   * @param entry The root's entry.
   * @return `true` to go on; `false` once one is missing, which ends the listing.
   */
  bool Visit(const card::Entry &entry) override {
    const std::string_view name{entry.name.data()};
    if (entry.folder || !name.ends_with(kDeviceTreeSuffix)) {
      return true;
    }
    TextLine path;
    path << kKernelPrefixFolder << name;
    m_bReady = card::Stat(path.View(), nullptr) == card::Result::Ok;
    return m_bReady;
  }

  /** @brief Whether every device tree seen so far is in the folder. @return `true` until one is missing. */
  [[nodiscard]] bool Ready() const { return m_bReady; }

private:
  bool m_bReady = true;  ///< Whether every device tree seen is there; `true` at the start.
};

}  // namespace

bool CardKernelFiles::Exists(std::string_view path) { return card::Stat(path, nullptr) == card::Result::Ok; }

bool CardKernelFiles::Rename(std::string_view from, std::string_view to) { return card::Rename(from, to) == card::Result::Ok; }

bool CardKernelFiles::Remove(std::string_view path) {
  const card::Result removed = card::Remove(path);
  return removed == card::Result::Ok || removed == card::Result::NotFound;
}

std::optional<crypto::Sha256Digest> CardKernelFiles::Digest(std::string_view path) {
  card::File file;
  if (file.Open(path, card::Mode::Read) != card::Result::Ok) {
    return std::nullopt;
  }
  crypto::Sha256 hash;
  std::array<char, kDigestChunkBytes> chunk{};
  for (;;) {
    std::size_t read = 0;
    if (file.Read(chunk, read) != card::Result::Ok) {
      return std::nullopt;
    }
    if (read == 0) {
      break;
    }
    hash.Update(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t *>(chunk.data()), read));  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the file's bytes as bytes
  }
  return hash.Finish();
}

admin::PrefixState CardKernelFiles::Prefix() { return m_Switch.State(); }

bool CardKernelFiles::DeviceTreesReady() {
  DeviceTreeCheck check;
  return card::List(std::string_view{}, check) == card::Result::Ok && check.Ready();
}

bool CardKernelFiles::ConfigReady() { return m_Switch.Ready(); }

bool CardKernelFiles::NamePrefix() { return m_Switch.Name(); }

bool CardKernelFiles::UnnamePrefix() { return m_Switch.Unname(); }

std::optional<std::string_view> CardKernelFiles::ReadWhole(std::string_view path, std::span<char> room) {
  card::File file;
  std::size_t length = 0;
  if (file.Open(path, card::Mode::Read) != card::Result::Ok || file.Read(room, length) != card::Result::Ok || !file.AtEnd()) {
    return std::nullopt;
  }
  return std::string_view{room.data(), length};
}

bool CardKernelFiles::WriteAt(std::string_view path, const admin::ConfigEdit &edit) {
  // Opened to write at the end rather than emptied, then moved back to the edit's place.
  card::File file;
  const bool written = file.Open(path, card::Mode::Append) == card::Result::Ok && file.Seek(edit.offset) == card::Result::Ok &&
                       file.Write(edit.bytes) == card::Result::Ok;
  const bool closed = file.Close() == card::Result::Ok;
  return written && closed;
}

CardKernelStore::CardKernelStore()
    : m_Paths{.root = PathInto(kCardRoot, kBoardKernelName, {}, m_Root),
              .root_incoming = PathInto(kCardRoot, kBoardKernelName, card::kNewSuffix, m_RootIncoming),
              .preferred = PathInto(kKernelPrefixFolder, kBoardKernelName, {}, m_Preferred),
              .preferred_incoming = PathInto(kKernelPrefixFolder, kBoardKernelName, card::kNewSuffix, m_PreferredIncoming)} {}

std::string_view CardKernelStore::Incoming() const { return m_Target == admin::KernelSlot::kPreferred ? m_Paths.preferred_incoming : m_Paths.root_incoming; }

bool CardKernelStore::Begin() {
  static_cast<void>(m_File.Close());
  m_Target = admin::TargetSlot(m_Files, m_Paths);
  // Refused before the upload, so a card without the layout is never written to; PutKernelInPlace() asks again before the switch.
  if (!m_Files.ConfigReady()) {
    LogLine(kAdminLogSource, LogError) << "No new kernel: config.txt has no prefix line of its own, " << admin::kPrefixLineOn << " or " << admin::kPrefixLineOff;
    return false;
  }
  if (m_Target == admin::KernelSlot::kPreferred && !m_Files.DeviceTreesReady()) {
    LogLine(kAdminLogSource, LogError) << "No new kernel: " << kKernelPrefixFolder << " lacks a device tree of the card's root";
    return false;
  }
  static_cast<void>(m_Hash.Finish());  // Starts the digest afresh.
  m_nWrittenBytes = 0;
  m_fWriteSeconds = 0.0;
  return !Incoming().empty() && m_File.Open(Incoming(), card::Mode::Write) == card::Result::Ok;
}

bool CardKernelStore::Append(std::span<const char> bytes) {
  const ClockTicks started = ClockNow();
  const bool written = m_File.Write(bytes) == card::Result::Ok;
  m_fWriteSeconds += Seconds(ClockNow() - started);
  if (!written) {
    return false;
  }
  m_nWrittenBytes += bytes.size();
  m_Hash.Update(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t *>(bytes.data()), bytes.size()));  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the piece's bytes as bytes
  return true;
}

bool CardKernelStore::Commit() {
  if (m_File.Close() != card::Result::Ok) {
    Discard();
    LogLine(kAdminLogSource, LogError) << "New kernel " << Incoming() << " could not be closed: not switched to";
    return false;
  }
  const crypto::Sha256Digest sent = m_Hash.Finish();
  const admin::KernelPlacement placed = admin::PutKernelInPlace(m_Files, m_Paths, m_Target, sent);
  if (placed) {
    m_Installed = sent;
  }
  const std::string_view slot = m_Target == admin::KernelSlot::kPreferred ? m_Paths.preferred : m_Paths.root;
  LogLine(kAdminLogSource, placed ? LogNotice : LogError) << "New kernel of " << m_nWrittenBytes << " bytes written to " << Incoming() << " in "
                                                          << Fixed{.value = m_fWriteSeconds, .decimals = kWriteSecondsDecimals} << " s of card writes, "
                                                          << SwitchWords(placed.made) << " as " << slot;
  LogConfigPrefix(m_Files, "After the install");
  return static_cast<bool>(placed);
}

bool CardKernelStore::KernelStartable() {
  if (admin::KernelStartable(m_Files, m_Paths, m_Installed)) {
    return true;
  }
  LogLine(kAdminLogSource, LogError) << "No restart: config.txt starts " << StartedKernel() << ", which is missing or not the kernel installed";
  return false;
}

void CardKernelStore::LogPlace() {
  LogConfigPrefix(m_Files, "At this start");
  LogLine(kAdminLogSource, LogNotice) << "By config.txt's prefix line the firmware started " << StartedKernel();
}

void LogKernelPlace() {
  CardKernelStore store;
  store.LogPlace();
}

std::string_view CardKernelStore::StartedKernel() { return admin::BootedSlot(m_Files, m_Paths) == admin::KernelSlot::kPreferred ? m_Paths.preferred : m_Paths.root; }

void CardKernelStore::Discard() {
  static_cast<void>(m_File.Close());
  if (!Incoming().empty()) {
    static_cast<void>(card::Remove(Incoming()));
  }
}

}  // namespace prvsly
