/**
 * @file card_disk_store.cpp
 * @brief The Pi as the disk routes use it: see `card_disk_store.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin-disks/card_disk_store.hpp"

#include "core/memory/span_at.hpp"
#include "core/next/next_folder.hpp"
#include "core/text/text_line.hpp"
#include "emulator/previous/machine/next_machine.h"
#include "emulator/previous/machine/next_settings.hpp"
#include "emulator/previous/machine/state.hpp"

#include <algorithm>
#include <array>

namespace prvsly {

namespace {

/// Bytes in a KB of `card::Space`: `1024`.
constexpr std::uint64_t kBytesPerKb = 1024;

/// What starts a hidden file's name, which no listing shows: `'.'`.
constexpr char kHidden = '.';

/** @brief Puts each entry of a folder the card lists into a `next::CardFolder`. */
class FolderRows final : public card::ListVisitor {
public:
  /**
   * @brief Rows over a folder to fill.
   * @param out The folder, emptied; it outlives the rows.
   */
  explicit FolderRows(next::CardFolder &out) : m_pOut(&out) { out.Clear(); }

  /**
   * @brief Adds an entry, but for a hidden one and for one past what the folder holds.
   * @param entry The entry.
   * @return `true`, for the next entry.
   */
  bool Visit(const card::Entry &entry) override {
    const std::string_view name{entry.name.data()};
    if (!name.empty() && name.front() != kHidden) {
      static_cast<void>(m_pOut->Add(name, entry.folder));
    }
    return true;
  }

private:
  next::CardFolder *m_pOut;  ///< The folder; never null.
};

/**
 * @brief Where Previous's settings put the card's root: the `root` setting as a folder, ending in `/`.
 * @return It, such as `/`; empty if it does not fit.
 */
TextLine SettingsRoot() {
  std::array<char, next::kCardPathBytes> root{};
  prvsly_next_card_path(root.data(), static_cast<unsigned>(root.size()), "", "");
  TextLine line;
  line << root.data();
  return line;
}

/**
 * @brief A path from the card's root as Previous's settings hold it.
 * @param path The path, from the card's root, such as `/disks/a.dd`.
 * @return The settings' path; empty if it does not fit.
 */
TextLine SettingsPath(std::string_view path) {
  TextLine relative;
  relative << (path.starts_with(next::kPathSeparator) ? path.substr(1) : path);
  std::array<char, next::kCardPathBytes> settings{};
  prvsly_next_card_path(settings.data(), static_cast<unsigned>(settings.size()), "", relative.CString());
  TextLine line;
  line << settings.data();
  return line;
}

/**
 * @brief A path from Previous's settings as a path from the card's root.
 * @param image The settings' path.
 * @param root The settings' root (`SettingsRoot()`).
 * @return The path, such as `/disks/a.dd`; empty for one outside the root.
 */
TextLine CardPathOf(std::string_view image, std::string_view root) {
  TextLine line;
  if (!root.empty() && image.starts_with(root)) {
    line << next::kPathSeparator << image.substr(root.size());
  }
  return line;
}

}  // namespace

bool CardDiskStore::List(std::string_view folder, next::CardFolder &out) {
  FolderRows rows(out);
  if (card::List(folder, rows) != card::Result::Ok) {
    out.Clear();
    return false;
  }
  return true;
}

std::optional<std::uint64_t> CardDiskStore::FileBytes(std::string_view path) {
  card::Entry entry;
  if (card::Stat(path, &entry) != card::Result::Ok || entry.folder) {
    return std::nullopt;
  }
  return entry.size;
}

std::optional<std::uint64_t> CardDiskStore::FreeBytes() {
  card::Space space;
  if (card::FreeSpace(space) != card::Result::Ok) {
    return std::nullopt;
  }
  return space.free_kb * kBytesPerKb;
}

bool CardDiskStore::ReadAt(std::string_view path, std::uint64_t offset, std::span<char> out) {
  card::File file;
  if (file.Open(path, card::Mode::Read) != card::Result::Ok || file.Seek(offset) != card::Result::Ok) {
    return false;
  }
  std::size_t filled = 0;
  while (filled < out.size()) {
    std::size_t read = 0;
    if (file.Read(out.subspan(filled), read) != card::Result::Ok || read == 0) {
      return false;
    }
    filled += read;
  }
  return true;
}

std::optional<std::uint64_t> CardDiskStore::OpenSource(std::string_view path) {
  if (m_Source.Open(path, card::Mode::Read) != card::Result::Ok) {
    return std::nullopt;
  }
  return m_Source.Size();
}

std::optional<std::size_t> CardDiskStore::ReadSource(std::span<char> out) {
  std::size_t read = 0;
  if (m_Source.Read(out, read) != card::Result::Ok) {
    return std::nullopt;
  }
  return read;
}

bool CardDiskStore::OpenTarget(std::string_view path) { return m_Target.Open(path, card::Mode::Write) == card::Result::Ok; }

bool CardDiskStore::WriteTarget(std::span<const char> bytes) { return m_Target.Write(bytes) == card::Result::Ok; }

bool CardDiskStore::CloseCopy() {
  if (m_Source.IsOpen()) {
    static_cast<void>(m_Source.Close());  // What was read is all that mattered of it.
  }
  return !m_Target.IsOpen() || m_Target.Close() == card::Result::Ok;
}

bool CardDiskStore::Replace(std::string_view from, std::string_view to) {
  const card::Result removed = card::Remove(to);
  return (removed == card::Result::Ok || removed == card::Result::NotFound) && card::Rename(from, to) == card::Result::Ok;
}

bool CardDiskStore::RequestPlace(std::string_view from, std::string_view to, std::string_view guarded) {  // NOLINT(bugprone-easily-swappable-parameters): three paths, in DiskStore::RequestPlace()'s order
  const TextLine settings_from = SettingsPath(from);
  const TextLine settings_to = SettingsPath(to);
  const TextLine settings_guarded = SettingsPath(guarded);
  return !settings_from.View().empty() && !settings_to.View().empty() && !settings_guarded.View().empty() &&
         prvsly_next_request_place(settings_from.CString(), settings_to.CString(), settings_guarded.CString()) != 0;
}

admin::PlaceOutcome CardDiskStore::TakePlaceOutcome() {
  switch (prvsly_next_take_place_outcome()) {
    case PRVSLY_PLACE_WAITS:
      return admin::PlaceOutcome::kWaits;
    case PRVSLY_PLACE_DONE:
      return admin::PlaceOutcome::kDone;
    case PRVSLY_PLACE_HELD:
      return admin::PlaceOutcome::kHeld;
    case PRVSLY_PLACE_FAILED:
      return admin::PlaceOutcome::kFailed;
    default:
      return admin::PlaceOutcome::kNone;
  }
}

bool CardDiskStore::Remove(std::string_view path) {
  const card::Result removed = card::Remove(path);
  return removed == card::Result::Ok || removed == card::Result::NotFound;
}

bool CardDiskStore::MakeFolder(std::string_view path) { return card::MakeFolder(path) == card::Result::Ok; }

admin::Slots CardDiskStore::ReadSlots() {
  const machine::Drives drives = machine::LatestSettings().next.drives;
  const TextLine root = SettingsRoot();
  admin::Slots slots{};
  for (std::size_t slot = 0; slot < slots.size(); ++slot) {
    const machine::DriveSettings &drive = At(std::span{drives}, slot);
    admin::SlotState &state = At(std::span{slots}, slot);
    state.device = drive.device;
    state.inserted = drive.inserted;
    state.write_protected = drive.write_protected;
    static_cast<void>(state.image.Set(CardPathOf(drive.image.View(), root.View()).View()));
  }
  return slots;
}

bool CardDiskStore::RequestBoot(std::string_view path) {
  const TextLine settings = SettingsPath(path);
  return !settings.View().empty() &&
         prvsly_next_request_drive(static_cast<unsigned>(admin::kBootSlot), PRVSLY_DRIVE_HARD_DISK, settings.CString(), PRVSLY_DRIVE_KEEP_PROTECTION) != 0;
}

bool CardDiskStore::RequestDisc(std::size_t slot, std::string_view path) {
  if (path.empty()) {
    return prvsly_next_request_drive(static_cast<unsigned>(slot), PRVSLY_DRIVE_NONE, "", 0) != 0;
  }
  const TextLine settings = SettingsPath(path);
  return !settings.View().empty() && prvsly_next_request_drive(static_cast<unsigned>(slot), PRVSLY_DRIVE_CD_ROM, settings.CString(), 1) != 0;
}

}  // namespace prvsly
