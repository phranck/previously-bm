/**
 * @file card_password_file.cpp
 * @brief The admin's password line on the card: see `card_password_file.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/card_password_file.hpp"

#include "boards/raspberry-pi/storage/replaced_file.hpp"

namespace prvsly {

admin::FileRead CardPasswordFile::Read(std::span<char> line) {
  const card::ReplacedRead read = card::ReadReplaced(kCardPasswordPath, line);
  if (read.absent) {
    return {};
  }
  if (!read.opened) {
    return {.state = admin::FileState::kUnreadable, .length = 0};
  }
  return {.state = admin::FileState::kPresent, .length = read.length};
}

bool CardPasswordFile::Replace(std::string_view line) { return card::WriteReplaced(kCardPasswordPath, line); }

}  // namespace prvsly
