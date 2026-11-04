/**
 * @file card_password_file.hpp
 * @brief The admin's password line, in a file in the card's root.
 *
 * The file is `PRVSLY_ADMIN_PASSWORD_FILE` and is replaced whole
 * (`boards/raspberry-pi/storage/replaced_file.hpp`), so a power cut leaves the
 * old line or the new one. The admin's file routes name no entry for it, so
 * none of them serves or replaces it (`interface/admin-listed-files/listed_files.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_CARD_PASSWORD_FILE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_CARD_PASSWORD_FILE_HPP_

#include "core/settings/settings.h"
#include "interface/admin-access/password_file.hpp"

#include <span>
#include <string_view>

namespace prvsly {

/// The password file's path on the card: `"/previously.password"`, `PRVSLY_ADMIN_PASSWORD_FILE` in the card's root. The admin's file routes have no entry with this path (`CardListedFileStore`).
inline constexpr std::string_view kCardPasswordPath = "/" PRVSLY_ADMIN_PASSWORD_FILE;

/** @brief The password file on the card. */
class CardPasswordFile final : public admin::PasswordFile {
public:
  /**
   * @brief Reads the file.
   * @param line Where the bytes go; a longer file is read as far as it holds.
   * @return `kAbsent` if the card says there is no file (nor a new one that a cut-off replacement left); `kUnreadable` if there is one and it cannot be opened; otherwise `kPresent` with the bytes read.
   */
  [[nodiscard]] admin::FileRead Read(std::span<char> line) override;

  /**
   * @brief Replaces the file with a line.
   * @param line The new content.
   * @return `true` once the new line is the file; `false` if the card refused a step, and then the old file is unchanged.
   */
  [[nodiscard]] bool Replace(std::string_view line) override;
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_CARD_PASSWORD_FILE_HPP_
