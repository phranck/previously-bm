/**
 * @file card_disc_store.hpp
 * @brief The folder on the card the software catalog's CD images are downloaded into: `admin::kDiscsPath`, `/disks/discs`, the Discs folder of the File Viewer.
 *
 * An image is written under its `.part` name with `card::Mode::Write`, then
 * closed and renamed to its final name, so a slot never offers a half
 * written image. The room is the card's free space (`card::FreeSpace()`). The
 * download runs in a task of its own on core 0 and writes through FatFs,
 * which waits while the other core is in it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_SOFTWARE_CARD_DISC_STORE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_SOFTWARE_CARD_DISC_STORE_HPP_

#include "boards/raspberry-pi/storage/card.hpp"
#include "interface/admin-software/disc_store.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly {

/** @brief The Discs folder on the card, and the one image being written into it. */
class CardDiscStore final : public admin::DiscStore {
public:
  /** @brief A store over the card, with no image open. */
  CardDiscStore() = default;

  /**
   * @brief Whether an image is in the folder.
   * @param name Its file name.
   * @return `true` where a file, not a folder, of that name is there.
   */
  [[nodiscard]] bool Has(std::string_view name) override;

  /**
   * @brief The card's free bytes.
   * @return Them; none where the card does not tell them.
   */
  [[nodiscard]] std::optional<std::uint64_t> Room() override;

  /**
   * @brief Makes the folder where it is missing, and opens a file in it, empty, closing any this held.
   * @param name Its file name.
   * @return `true` once it is open; `false` for a name whose path does not fit `card::kPathBytes`, and where the card refuses.
   */
  [[nodiscard]] bool Begin(std::string_view name) override;

  /**
   * @brief Appends bytes to the open file.
   * @param bytes All of them.
   * @return `true` once the card took them all; `false` where it took fewer, which means it is full, and while nothing is open.
   */
  [[nodiscard]] bool Write(std::span<const std::uint8_t> bytes) override;

  /**
   * @brief Closes the open file and renames it, in place of any file of the final name.
   * @param written The name it was written under.
   * @param kept The name it keeps.
   * @return `true` once it is there under @p kept; `false` where the close or the rename failed, and the file written is then deleted.
   */
  [[nodiscard]] bool Keep(std::string_view written, std::string_view kept) override;

  /**
   * @brief Closes the open file, where one is, and deletes it.
   * @param written The name it was written under.
   */
  void Drop(std::string_view written) override;

  /**
   * @brief Deletes every file of the folder whose name ends in a suffix. A file the card will not delete stays.
   * @param suffix The suffix.
   */
  void ClearEnding(std::string_view suffix) override;

  /**
   * @brief Deletes one file of the folder through `card::Remove()`.
   * @param name Its file name.
   * @return `kRemoved` once it is gone; `kAbsent` where the card finds no file of that name; `kFailed` for a name whose path does not fit `card::kPathBytes`, and for any other result of the card.
   */
  [[nodiscard]] admin::DiscRemoval Remove(std::string_view name) override;

private:
  card::File m_File{};  ///< The image being written; closed while none is, and at the start.
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_SOFTWARE_CARD_DISC_STORE_HPP_
