/**
 * @file any_case.cpp
 * @brief Texts compared in any case: see `any_case.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/text/any_case.hpp"

#include <algorithm>
#include <cctype>

namespace prvsly {

namespace {

/**
 * @brief A character in lower case.
 * @param character The character, any byte.
 * @return Its small letter for a capital; any other as it is.
 */
char Lower(char character) { return static_cast<char>(std::tolower(static_cast<unsigned char>(character))); }

/**
 * @brief Whether two characters are the same, in any case.
 * @param one The one.
 * @param other The other.
 * @return `true` if they are.
 */
bool SameAnyCase(char one, char other) { return Lower(one) == Lower(other); }

}  // namespace

bool EqualAnyCase(std::string_view text, std::string_view other) { return std::ranges::equal(text, other, SameAnyCase); }

bool ContainsAnyCase(std::string_view text, std::string_view part) {
  return part.empty() || std::ranges::search(text, part, SameAnyCase).begin() != text.end();
}

bool EndsAnyCase(std::string_view text, std::string_view end) {
  return text.size() >= end.size() && EqualAnyCase(text.substr(text.size() - end.size()), end);
}

bool BeforeAnyCase(std::string_view text, std::string_view other) {
  return std::ranges::lexicographical_compare(text, other, [](char one, char two) { return Lower(one) < Lower(two); });
}

}  // namespace prvsly
