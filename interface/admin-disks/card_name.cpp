/**
 * @file card_name.cpp
 * @brief The names of files on the card a request may send: see `card_name.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-disks/card_name.hpp"

#include <algorithm>
#include <string_view>

namespace prvsly::admin {

namespace {

/// The characters a name may hold besides letters and digits: `.`, `_` and `-`.
constexpr std::string_view kNamePunctuation = "._-";

/**
 * @brief Whether a character may stand in a name.
 * @param character Any character.
 * @return `true` for an ASCII letter, a digit and `kNamePunctuation`.
 */
bool InName(char character) {
  return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') || (character >= '0' && character <= '9') ||
         kNamePunctuation.find(character) != std::string_view::npos;
}

}  // namespace

bool IsCardName(std::string_view text) { return !text.empty() && text.size() <= kCardNameBytesMax && std::ranges::all_of(text, InName); }

}  // namespace prvsly::admin
