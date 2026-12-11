/**
 * @file disk_store.hpp
 * @brief What the disk routes ask of the machine: the card's folders and files, a copy written piece by piece, and the NeXT's SCSI drives.
 *
 * The routes and the copy decide everything (`disk_routes.hpp`,
 * `copy_job.hpp`); a store only reads and writes. Every path a store is given
 * is one the routes built from their own table and from names the card
 * listed (`card_layout.hpp`), from the card's root, such as
 * `/disks/nextstep-3.3.dd`. The Pi's store reads the card and the emulator's
 * settings (`boards/raspberry-pi/admin-disks`); the desktop and the tests use
 * one in memory (`memory_disk_store.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_DISKS_DISK_STORE_HPP_
#define PRVSLY_INTERFACE_ADMIN_DISKS_DISK_STORE_HPP_

#include "core/next/next_choices.hpp"
#include "core/next/next_folder.hpp"
#include "core/next/next_images.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::admin {

/// The SCSI drives the NeXT has, `7`, which the requests number from `0` (`next::kScsiTargets`).
inline constexpr std::size_t kSlots = next::kScsiTargets;

/// The drive whose disk the machine boots: `0`, the first. A disc never goes there and is never taken out of it.
inline constexpr std::size_t kBootSlot = 0;

/** @brief One SCSI drive as the emulator's settings hold it. */
struct SlotState {
  next::ScsiDevice device = next::ScsiDevice::None;  ///< What the drive is; none by default.
  bool inserted = false;                             ///< Whether a disk is in it; `false` by default.
  bool write_protected = false;                      ///< Whether its disk is write protected; `false` by default.
  next::ImagePath image{};                           ///< The disk's image as a path from the card's root; empty by default and for a drive with none.
};

/// Every SCSI drive, in the order of their numbers.
using Slots = std::array<SlotState, kSlots>;

/** @brief How a file placement stands (`DiskStore::RequestPlace()`). */
enum class PlaceOutcome : std::uint8_t {
  kNone,    ///< None is asked, or its outcome was taken; the default.
  kWaits,   ///< It waits for the emulator.
  kDone,    ///< The file is in its place.
  kHeld,    ///< A drive holds the guarded image, so nothing moved.
  kFailed,  ///< The card refused the move; the place may be empty, and the file is where it was.
};

/** @brief The machine as the disk routes use it. */
class DiskStore {
public:
  DiskStore() = default;
  DiskStore(const DiskStore &) = delete;
  DiskStore &operator=(const DiskStore &) = delete;
  DiskStore(DiskStore &&) = delete;
  DiskStore &operator=(DiskStore &&) = delete;
  virtual ~DiskStore() = default;

  /**
   * @brief Lists a folder: its files and folders, without `.` and `..` and without names that start with `.`.
   * @param folder The folder's path.
   * @param out Where the rows go, unsorted; emptied first. Rows past what it holds are left out.
   * @return `true` once the folder is read; `false` if there is no such folder or it cannot be read, and then @p out is empty.
   */
  [[nodiscard]] virtual bool List(std::string_view folder, next::CardFolder &out) = 0;

  /**
   * @brief The size of a file.
   * @param path The file's path.
   * @return Its bytes; none if there is no file at the path, for a folder too.
   */
  [[nodiscard]] virtual std::optional<std::uint64_t> FileBytes(std::string_view path) = 0;

  /**
   * @brief How much room the card has left.
   * @return The free bytes; none if the card cannot say.
   */
  [[nodiscard]] virtual std::optional<std::uint64_t> FreeBytes() = 0;

  /**
   * @brief Reads bytes from a place in a file, with a handle of its own, so a copy that runs is not disturbed.
   * @param path The file's path.
   * @param offset Where the bytes start.
   * @param out Where they go; filled whole or not at all.
   * @return `true` once @p out is filled; `false` if the file is shorter or cannot be read.
   */
  [[nodiscard]] virtual bool ReadAt(std::string_view path, std::uint64_t offset, std::span<char> out) = 0;

  /**
   * @brief Opens the file a copy reads from, closing the one open before.
   * @param path The file's path.
   * @return Its bytes; none if it cannot be opened.
   */
  [[nodiscard]] virtual std::optional<std::uint64_t> OpenSource(std::string_view path) = 0;

  /**
   * @brief Reads on in the copy's source.
   * @param out Where the bytes go.
   * @return The bytes read, `0` at the file's end; none if the card failed.
   */
  [[nodiscard]] virtual std::optional<std::size_t> ReadSource(std::span<char> out) = 0;

  /**
   * @brief Opens the file a copy writes, empty, closing the one open before.
   * @param path The file's path; its folder exists.
   * @return `true` once it is open; `false` if it cannot be made.
   */
  [[nodiscard]] virtual bool OpenTarget(std::string_view path) = 0;

  /**
   * @brief Writes on at the end of the copy's target.
   * @param bytes What to write.
   * @return `true` once all of it is written; `false` if the card took less, which means it is full.
   */
  [[nodiscard]] virtual bool WriteTarget(std::span<const char> bytes) = 0;

  /**
   * @brief Closes the copy's source and target.
   * @return `true` if everything written to the target reached the card, and when no target was open; `false` if not.
   */
  [[nodiscard]] virtual bool CloseCopy() = 0;

  /**
   * @brief Puts a file in another's place: the other is removed if it is there, then the file takes its path.
   * @param from The file's path.
   * @param to The path it takes.
   * @return `true` once @p from is at @p to.
   */
  [[nodiscard]] virtual bool Replace(std::string_view from, std::string_view to) = 0;

  /**
   * @brief Asks for a file to be put in another's place, as `Replace()` does, but only while no drive of the NeXT holds an image.
   *
   * The emulator alone changes what the drives hold, so it checks and moves in one step, and the image cannot go into a drive in between. A copy's last step asks it (`copy_job.hpp`).
   *
   * @param from The file's path.
   * @param to The path it takes.
   * @param guarded The image no drive may hold.
   * @return `true` once it is asked, and `TakePlaceOutcome()` then answers it; `false` while an earlier one waits or its outcome is not taken.
   */
  [[nodiscard]] virtual bool RequestPlace(std::string_view from, std::string_view to, std::string_view guarded) = 0;

  /**
   * @brief The outcome of the placement asked last; a final one is taken, so the next call answers `PlaceOutcome::kNone`.
   * @return `kNone` where none is asked, `kWaits` while it waits, `kDone`, `kHeld` or `kFailed` once it is answered.
   */
  [[nodiscard]] virtual PlaceOutcome TakePlaceOutcome() = 0;

  /**
   * @brief Removes a file.
   * @param path The file's path.
   * @return `true` once there is no file at the path, also if there was none.
   */
  virtual bool Remove(std::string_view path) = 0;

  /**
   * @brief Makes a folder, in a folder that exists.
   * @param path The folder's path.
   * @return `true` once it exists, also if it existed.
   */
  [[nodiscard]] virtual bool MakeFolder(std::string_view path) = 0;

  /**
   * @brief The NeXT's SCSI drives as its settings hold them now.
   * @return Every drive; an image whose path does not start at the card's root is left empty.
   */
  [[nodiscard]] virtual Slots ReadSlots() = 0;

  /**
   * @brief Asks for the NeXT to boot a disk: the first drive becomes a hard disk with the image in it, and the NeXT starts from SCSI.
   * @param path The image's path.
   * @return `true` once it is asked; `false` while an earlier request of the drives waits.
   */
  [[nodiscard]] virtual bool RequestBoot(std::string_view path) = 0;

  /**
   * @brief Asks for a disc to go into a drive as a write protected CD-ROM, or for the drive's disc to come out.
   * @param slot The drive, from `1` to `kSlots - 1`.
   * @param path The disc's path; empty takes the drive's disc out as the Control Board's Eject does, the drive keeping its kind.
   * @return `true` once it is asked; `false` while an earlier request of the drives waits.
   */
  [[nodiscard]] virtual bool RequestDisc(std::size_t slot, std::string_view path) = 0;
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_DISKS_DISK_STORE_HPP_
