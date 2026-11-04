/**
 * @file trim.hpp
 * @brief A text without the blanks at its ends.
 *
 * A settings file's lines, a resolver file's lines and the headers of an HTTP
 * request all leave out the same kind of characters around a piece of text,
 * each with its own set of them. Pure, so `trim_test.cpp` tests it on the
 * host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_TEXT_TRIM_HPP_
#define PRVSLY_CORE_TEXT_TRIM_HPP_

#include <cstddef>
#include <string_view>

namespace prvsly {

/**
 * @brief Text without what it starts and ends with of a set of characters.
 * @param text Any text, also empty.
 * @param blanks The characters left out, such as `" \t"`; none cuts nothing.
 * @return The rest, a view into @p text, empty if @p text holds only characters of @p blanks.
 */
[[nodiscard]] inline std::string_view TrimmedText(std::string_view text, std::string_view blanks) {
  const std::size_t first = text.find_first_not_of(blanks);
  if (first == std::string_view::npos) {
    return {};
  }
  return text.substr(first, text.find_last_not_of(blanks) - first + 1);
}

}  // namespace prvsly

#endif  // PRVSLY_CORE_TEXT_TRIM_HPP_
