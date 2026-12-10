/**
 * @file card_update_choice.cpp
 * @brief Whether the Pi looks for new releases on its own, on the card: see `card_update_choice.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/card_update_choice.hpp"

#include "boards/raspberry-pi/storage/replaced_file.hpp"

#include <array>
#include <span>

namespace prvsly {

bool CardUpdateChoice::Automatic() {
  std::array<char, admin::kUpdateChoiceBytesMax> text{};
  const card::ReplacedRead read = card::ReadReplaced(kCardUpdateChoicePath, text);
  if (!read.opened || read.truncated) {
    return true;
  }
  return admin::AutomaticIn(std::string_view{text.data(), read.length});
}

bool CardUpdateChoice::Keep(bool automatic) {
  const std::string_view text = admin::UpdateChoiceText(automatic);
  return card::WriteReplaced(kCardUpdateChoicePath, std::span<const char>{text.data(), text.size()});
}

}  // namespace prvsly
