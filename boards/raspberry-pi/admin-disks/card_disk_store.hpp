/**
 * @file card_disk_store.hpp
 * @brief The Pi as the disk routes use it: the SD card through FatFs, and the NeXT's SCSI drives through the emulator's settings.
 *
 * The card's files go through `card::` (`boards/raspberry-pi/storage`), so a
 * copy's pieces never pass the C library the emulator reads its disks with.
 * The drives are read from the settings the emulator last published
 * (`machine::LatestSettings()`), and a change of one is asked of the
 * emulator (`prvsly_next_request_drive()`), which takes it up at its next
 * tick as the Control Board's Disks panel sets a drive: a new hard disk, or a
 * drive's new kind, starts the NeXT again once NeXTSTEP has shut down, and a
 * disc changed in a CD-ROM drive goes into the running NeXT at once. A path
 * here is one from the card's root, such as
 * `/disks/nextstep-3.3.dd`; Previous's settings hold it after the `root`
 * setting (`prvsly_next_card_root()`), and an image outside that root is
 * none the admin lists.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_DISKS_CARD_DISK_STORE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_DISKS_CARD_DISK_STORE_HPP_

#include "boards/raspberry-pi/storage/card.hpp"
#include "interface/admin-disks/disk_store.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly {

/** @brief The card and the drives of the Pi. */
class CardDiskStore final : public admin::DiskStore {
public:
  /**
   * @brief Lists a folder of the card.
   * @param folder The folder's path.
   * @param out Where the rows go.
   * @return `false` if the card cannot list it.
   */
  [[nodiscard]] bool List(std::string_view folder, next::CardFolder &out) override;

  /**
   * @brief A file's size on the card.
   * @param path The file's path.
   * @return Its bytes; none for no file, and for a folder.
   */
  [[nodiscard]] std::optional<std::uint64_t> FileBytes(std::string_view path) override;

  /**
   * @brief The card's free room (`card::FreeSpace()`).
   * @return The free bytes; none if FatFs cannot say.
   */
  [[nodiscard]] std::optional<std::uint64_t> FreeBytes() override;

  /**
   * @brief Reads bytes from a place in a file, with a file of its own.
   * @param path The file's path.
   * @param offset Where.
   * @param out Where the bytes go, whole.
   * @return `false` if the file is shorter or cannot be read.
   */
  [[nodiscard]] bool ReadAt(std::string_view path, std::uint64_t offset, std::span<char> out) override;

  /**
   * @brief Opens the copy's source.
   * @param path The file's path.
   * @return Its bytes; none if it cannot be opened.
   */
  [[nodiscard]] std::optional<std::uint64_t> OpenSource(std::string_view path) override;

  /**
   * @brief Reads on in the source.
   * @param out Where the bytes go.
   * @return The bytes read; none if the card failed.
   */
  [[nodiscard]] std::optional<std::size_t> ReadSource(std::span<char> out) override;

  /**
   * @brief Opens the copy's target, empty.
   * @param path The file's path.
   * @return `false` if the card cannot make it.
   */
  [[nodiscard]] bool OpenTarget(std::string_view path) override;

  /**
   * @brief Writes on at the target's end.
   * @param bytes What to write.
   * @return `false` if the card took less.
   */
  [[nodiscard]] bool WriteTarget(std::span<const char> bytes) override;

  /**
   * @brief Closes the copy's files.
   * @return `false` if what was written to the target did not reach the card.
   */
  [[nodiscard]] bool CloseCopy() override;

  /**
   * @brief Removes the file at @p to if there is one, then renames @p from onto it, as FatFs renames only onto a free name.
   * @param from The file's path.
   * @param to Its new path.
   * @return `true` once @p from is at @p to.
   */
  [[nodiscard]] bool Replace(std::string_view from, std::string_view to) override;

  /**
   * @brief Asks the emulator to put a file in another's place while no drive holds an image (`prvsly_next_request_place()`), with every path in the settings' form.
   * @param from The file's path.
   * @param to Its new path.
   * @param guarded The image no drive may hold.
   * @return `false` while an earlier placement waits or its outcome is not taken, and for a path that does not fit the settings' form.
   */
  [[nodiscard]] bool RequestPlace(std::string_view from, std::string_view to, std::string_view guarded) override;

  /**
   * @brief The emulator's outcome of the placement asked last (`prvsly_next_take_place_outcome()`).
   * @return It; a final one is taken.
   */
  [[nodiscard]] admin::PlaceOutcome TakePlaceOutcome() override;

  /**
   * @brief Removes a file.
   * @param path The file's path.
   * @return `true` once there is none at the path.
   */
  bool Remove(std::string_view path) override;

  /**
   * @brief Makes a folder.
   * @param path The folder's path.
   * @return `true` once it exists.
   */
  [[nodiscard]] bool MakeFolder(std::string_view path) override;

  /**
   * @brief The NeXT's SCSI drives as Previous's settings hold them now.
   * @return Every drive, its image as a path from the card's root.
   */
  [[nodiscard]] admin::Slots ReadSlots() override;

  /**
   * @brief Asks the emulator for the first drive to hold the disk as a hard disk, its write protection as it was.
   * @param path The image's path.
   * @return `false` while a drive request waits.
   */
  [[nodiscard]] bool RequestBoot(std::string_view path) override;

  /**
   * @brief Asks the emulator for a drive to hold a disc as a write protected CD-ROM, or to take its disk out as the F12
   *        menu's Eject does (`prvsly_next_request_eject()`), the drive keeping its kind.
   * @param slot The drive.
   * @param path The disc's path; empty for nothing.
   * @return `false` while a drive request or an eject waits.
   */
  [[nodiscard]] bool RequestDisc(std::size_t slot, std::string_view path) override;

private:
  card::File m_Source;  ///< The copy's source; closed at the start.
  card::File m_Target;  ///< The copy's target; closed at the start.
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_DISKS_CARD_DISK_STORE_HPP_
