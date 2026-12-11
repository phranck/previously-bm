/**
 * @file memory_disk_store.hpp
 * @brief A machine for the disk routes that keeps its card in memory, for the tests and for the admin on the desktop, which has no card.
 *
 * Files and folders are kept by their paths. A drive's request is taken up at
 * once, as the emulator takes it up at its next tick on the Pi, and a
 * placement is answered as its outcome is asked. A test can make the card
 * full, a write or a close fail, the drives' requests wait, and a placement
 * wait for a number of asks.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_DISKS_MEMORY_DISK_STORE_HPP_
#define PRVSLY_INTERFACE_ADMIN_DISKS_MEMORY_DISK_STORE_HPP_

#include "interface/admin-disks/disk_store.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>

namespace prvsly::admin {

/** @brief A card and drives in memory. */
class MemoryDiskStore final : public DiskStore {
public:
  std::map<std::string, std::string, std::less<>> files;  ///< The files by path, with their bytes; none by default.
  std::map<std::string, std::uint64_t, std::less<>> declared_bytes;  ///< Sizes `FileBytes()` and `OpenSource()` give for files in place of their bytes, so a test names a disk of gigabytes without holding them; none by default.
  std::set<std::string, std::less<>> folders{"/"};        ///< The folders by path; the root alone by default.
  Slots slots{};                                          ///< The NeXT's drives; all empty by default.
  std::optional<std::uint64_t> free_bytes;                ///< What `FreeBytes()` answers; none, a card that cannot say, by default.
  std::optional<std::uint64_t> write_fails_after;         ///< The bytes of a target after which every write fails, as on a full card; none, writes that never fail, by default.
  bool close_fails = false;                               ///< Whether closing the target fails; `false` by default.
  bool requests_wait = false;                             ///< Whether the drives' requests are refused, as while an earlier one waits; `false` by default.
  int boot_requests = 0;                                  ///< How often `RequestBoot()` was taken; `0` by default.
  int disc_requests = 0;                                  ///< How often `RequestDisc()` was taken; `0` by default.
  int listings = 0;                                       ///< How often `List()` was asked, as each asks the card on the Pi; `0` by default.
  int file_lookups = 0;                                   ///< How often `FileBytes()` was asked, as each looks for a name on the card on the Pi; `0` by default.
  int reads = 0;                                          ///< How often `ReadAt()` was asked, as each opens a file and seeks in it on the Pi; `0` by default.
  std::size_t largest_write = 0;                          ///< The most bytes one `WriteTarget()` was given, as the card takes each as one write on the Pi; `0` by default.
  int place_waits = 0;                                    ///< How many asks for a placement's outcome answer that it still waits, as the emulator's tick is still to come on the Pi; `0`, an answer at the first ask, by default.

  /**
   * @brief Puts a file on the card, its folders with it.
   * @param path The file's path, from the root.
   * @param bytes Its bytes.
   */
  void Put(std::string_view path, std::string_view bytes) {
    for (std::size_t slash = path.find('/', 1); slash != std::string_view::npos; slash = path.find('/', slash + 1)) {
      folders.emplace(path.substr(0, slash));
    }
    files.insert_or_assign(std::string(path), std::string(bytes));
  }

  /**
   * @brief Lists a folder's files and folders that are right in it.
   * @param folder The folder's path.
   * @param out Where the rows go.
   * @return `false` for a folder there is not.
   */
  bool List(std::string_view folder, next::CardFolder &out) override {
    ++listings;
    out.Clear();
    if (!folders.contains(folder)) {
      return false;
    }
    for (const std::string &path : folders) {
      AddChild(folder, path, true, out);
    }
    for (const auto &[path, bytes] : files) {
      AddChild(folder, path, false, out);
    }
    return true;
  }

  /**
   * @brief A file's size.
   * @param path The path.
   * @return Its bytes, or the size `declared_bytes` gives it; none for no file.
   */
  std::optional<std::uint64_t> FileBytes(std::string_view path) override {
    ++file_lookups;
    const auto found = files.find(path);
    if (found == files.end()) {
      return std::nullopt;
    }
    const auto declared = declared_bytes.find(path);
    return declared == declared_bytes.end() ? found->second.size() : declared->second;
  }

  /**
   * @brief The card's room.
   * @return `free_bytes`.
   */
  std::optional<std::uint64_t> FreeBytes() override { return free_bytes; }

  /**
   * @brief Reads from a place in a file.
   * @param path The path.
   * @param offset Where.
   * @param out Where the bytes go, whole.
   * @return `false` for no file or one too short.
   */
  bool ReadAt(std::string_view path, std::uint64_t offset, std::span<char> out) override {
    ++reads;
    const auto found = files.find(path);
    if (found == files.end() || offset > found->second.size() || found->second.size() - offset < out.size()) {
      return false;
    }
    std::copy_n(found->second.begin() + static_cast<std::ptrdiff_t>(offset), out.size(), out.begin());
    return true;
  }

  /**
   * @brief Opens the copy's source.
   * @param path The path.
   * @return Its bytes; none for no file.
   */
  std::optional<std::uint64_t> OpenSource(std::string_view path) override {
    m_SourcePath = std::string(path);
    m_nSourceRead = 0;
    return FileBytes(path);
  }

  /**
   * @brief Reads on in the source.
   * @param out Where the bytes go.
   * @return The bytes read; none if the source is gone.
   */
  std::optional<std::size_t> ReadSource(std::span<char> out) override {
    const auto found = files.find(m_SourcePath);
    if (found == files.end()) {
      return std::nullopt;
    }
    const std::size_t count = std::min(out.size(), found->second.size() - m_nSourceRead);
    std::copy_n(found->second.begin() + static_cast<std::ptrdiff_t>(m_nSourceRead), count, out.begin());
    m_nSourceRead += count;
    return count;
  }

  /**
   * @brief Opens the copy's target, empty.
   * @param path The path, whose folder must exist.
   * @return `false` without its folder.
   */
  bool OpenTarget(std::string_view path) override {
    if (!folders.contains(path.substr(0, std::max<std::size_t>(path.rfind('/'), 1)))) {
      return false;
    }
    m_TargetPath = std::string(path);
    files.insert_or_assign(m_TargetPath, std::string{});
    return true;
  }

  /**
   * @brief Writes on at the target's end.
   * @param bytes What to write.
   * @return `false` past `write_fails_after`, or without a target.
   */
  bool WriteTarget(std::span<const char> bytes) override {
    const auto found = files.find(m_TargetPath);
    if (found == files.end() || (write_fails_after && found->second.size() + bytes.size() > *write_fails_after)) {
      return false;
    }
    found->second.append(bytes.data(), bytes.size());
    largest_write = std::max(largest_write, bytes.size());
    return true;
  }

  /**
   * @brief Closes the copy's files.
   * @return `false` if `close_fails` and a target was open.
   */
  bool CloseCopy() override {
    const bool had_target = !m_TargetPath.empty();
    m_SourcePath.clear();
    m_TargetPath.clear();
    return !(had_target && close_fails);
  }

  /**
   * @brief Puts a file in another's place.
   * @param from The file.
   * @param to Its new path.
   * @return `false` if @p from is not there.
   */
  bool Replace(std::string_view from, std::string_view to) override {
    const auto found = files.find(from);
    if (found == files.end()) {
      return false;
    }
    std::string bytes = std::move(found->second);
    files.erase(found);
    files.insert_or_assign(std::string(to), std::move(bytes));
    return true;
  }

  /**
   * @brief Asks for a file to be put in place while no drive holds an image; `TakePlaceOutcome()` answers it.
   * @param from The file.
   * @param to Its new path.
   * @param guarded The image no drive may hold.
   * @return `false` if `requests_wait`, or while an earlier one is not answered and taken.
   */
  bool RequestPlace(std::string_view from, std::string_view to, std::string_view guarded) override {
    if (requests_wait || m_Place) {
      return false;
    }
    m_Place = Placement{.from = std::string(from), .to = std::string(to), .guarded = std::string(guarded)};
    return true;
  }

  /**
   * @brief Answers the placement asked last, as the emulator does at its tick: `kWaits` for the first `place_waits` asks, then the drives in `slots` as they are at that ask decide.
   * @return `kNone` without one; `kWaits`; `kHeld` where a drive holds the guarded image; `kDone` once `Replace()` moved it; `kFailed` if it did not.
   */
  PlaceOutcome TakePlaceOutcome() override {
    if (!m_Place) {
      return PlaceOutcome::kNone;
    }
    if (place_waits > 0) {
      --place_waits;
      return PlaceOutcome::kWaits;
    }
    const Placement place = *m_Place;
    m_Place.reset();
    const bool held = std::ranges::any_of(slots, [&place](const SlotState &slot) { return slot.inserted && slot.image.View() == place.guarded; });
    if (held) {
      return PlaceOutcome::kHeld;
    }
    return Replace(place.from, place.to) ? PlaceOutcome::kDone : PlaceOutcome::kFailed;
  }

  /**
   * @brief Removes a file.
   * @param path The path.
   * @return `true`.
   */
  bool Remove(std::string_view path) override {
    if (const auto found = files.find(path); found != files.end()) {
      files.erase(found);
    }
    return true;
  }

  /**
   * @brief Makes a folder.
   * @param path The path.
   * @return `true`.
   */
  bool MakeFolder(std::string_view path) override {
    folders.emplace(path);
    return true;
  }

  /**
   * @brief The drives.
   * @return `slots`.
   */
  Slots ReadSlots() override { return slots; }

  /**
   * @brief Boots a disk at once.
   * @param path The image.
   * @return `false` if `requests_wait`.
   */
  bool RequestBoot(std::string_view path) override {
    if (requests_wait) {
      return false;
    }
    ++boot_requests;
    SlotState &boot = slots.at(kBootSlot);
    boot.device = next::ScsiDevice::HardDisk;
    boot.inserted = boot.image.Set(path);
    return true;
  }

  /**
   * @brief Puts a disc in, or takes it out, at once.
   * @param slot The drive.
   * @param path The disc; empty takes it out, the drive keeping its kind.
   * @return `false` if `requests_wait`.
   */
  bool RequestDisc(std::size_t slot, std::string_view path) override {
    if (requests_wait) {
      return false;
    }
    ++disc_requests;
    SlotState &drive = slots.at(slot);
    drive.inserted = !path.empty() && drive.image.Set(path);
    if (drive.inserted) {
      drive.device = next::ScsiDevice::CdRom;
    }
    drive.write_protected = drive.inserted;
    if (!drive.inserted) {
      drive.image.Clear();
    }
    return true;
  }

private:
  /** @brief A placement asked and not yet answered (`RequestPlace()`). */
  struct Placement {
    std::string from;     ///< The file; empty by default.
    std::string to;       ///< Its new path; empty by default.
    std::string guarded;  ///< The image no drive may hold; empty by default.
  };

  /**
   * @brief Adds a path to a listing if it lies right in the folder.
   * @param folder The folder's path.
   * @param path A file's or a folder's path.
   * @param is_folder Whether it is a folder.
   * @param out The listing.
   */
  static void AddChild(std::string_view folder, std::string_view path, bool is_folder, next::CardFolder &out) {
    const std::string_view prefix = folder == "/" ? std::string_view{} : folder;
    if (path.size() <= prefix.size() + 1 || !path.starts_with(prefix) || path.at(prefix.size()) != '/') {
      return;
    }
    const std::string_view name = path.substr(prefix.size() + 1);
    if (name.find('/') == std::string_view::npos && !name.starts_with('.')) {
      static_cast<void>(out.Add(name, is_folder));
    }
  }

  std::string m_SourcePath;     ///< The copy's source; empty while none is open.
  std::size_t m_nSourceRead = 0;  ///< The bytes of it read; `0` by default.
  std::string m_TargetPath;     ///< The copy's target; empty while none is open.
  std::optional<Placement> m_Place;  ///< The placement asked and not answered; none by default.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_DISKS_MEMORY_DISK_STORE_HPP_
