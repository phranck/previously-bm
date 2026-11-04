/**
 * @file card_listed_file_store.hpp
 * @brief The files of the admin's list (`interface/admin-listed-files/listed_files.hpp`), kept on the card.
 *
 * Each entry has the path the rest of the kernel already uses for its file,
 * all in the card's root. A file is sent as it is on the card, or, where a
 * replacement lost its power between removing the old file and renaming the
 * new one, as the new one (`card::ReadReplaced()` reads the same way). A file
 * is replaced through `card::WriteReplaced()`, the rule the settings file,
 * the password file and the start counter use: the new bytes go to the path
 * with `".new"` first, and only a whole new file takes the old one's place.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_CARD_LISTED_FILE_STORE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_CARD_LISTED_FILE_STORE_HPP_

#include "boards/raspberry-pi/storage/card_file_body.hpp"
#include "interface/admin-frame/body_leases.hpp"
#include "interface/admin-listed-files/listed_file_store.hpp"
#include "interface/admin-listed-files/listed_files.hpp"

#include <span>

namespace prvsly {

/** @brief The files of the list on the card. */
class CardListedFileStore final : public admin::ListedFileStore {
public:
  /**
   * @brief Opens a file of the list on the card, in a body of its own that no other answer is given while its connection reads it.
   * @param file Which file.
   * @return A body over the file, or over its new file where only that is there, lent until its connection gives it back; `kAbsent` if neither opens; `kBusy` if `admin::kBodiesPerConnection` bodies are lent. The name is the file's path without the root's `/`.
   */
  [[nodiscard]] admin::ListedFileBody Open(admin::ListedFile file) override;

  /**
   * @brief Replaces a file of the list on the card, through `card::WriteReplaced()`.
   * @param file Which file.
   * @param bytes The new bytes.
   * @return `true` once the new file is in place; `false` if the card refused a step, and then the old file is unchanged.
   */
  [[nodiscard]] bool Replace(admin::ListedFile file, std::span<const char> bytes) override;

private:
  /// The bodies the store lends, one per connection the admin keeps: each holds a path of `card::kPathBytes`, `640` bytes, and a FatFs file with its sector buffer of `FF_MAX_SS`, `512` bytes.
  using Bodies = admin::BodyLeases<CardFileBody, admin::kBodiesPerConnection>;

  Bodies m_Bodies;  ///< The bodies lent to answers; none lent at the start.
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_CARD_LISTED_FILE_STORE_HPP_
