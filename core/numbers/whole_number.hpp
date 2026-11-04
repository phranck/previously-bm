/**
 * @file whole_number.hpp
 * @brief A text that is all a whole number, in a base or decimal-or-hexadecimal.
 *
 * Settings, the test endpoints' queries, the simulator's script, the HTTP
 * head's `Content-Length` and the numbers of a stored password all read a
 * number the same way: the whole text is the number, or none is. None of them
 * parses it again. Pure computation, so `core/numbers/whole_number_test.cpp`
 * tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NUMBERS_WHOLE_NUMBER_HPP_
#define PRVSLY_CORE_NUMBERS_WHOLE_NUMBER_HPP_

#include <cctype>
#include <charconv>
#include <concepts>
#include <memory>
#include <optional>
#include <string_view>
#include <system_error>

namespace prvsly {

/// The base of a decimal number: `10`. `WholeNumber()`'s default.
inline constexpr int kDecimalBase = 10;

/// The base of a hexadecimal number: `16`.
inline constexpr int kHexadecimalBase = 16;

/**
 * @brief Digits in a base as a whole number, all of the text.
 * @tparam Number The type of the number: any integer type.
 * @param text The digits, a `-` before them allowed for a signed @p Number,
 *        as `std::from_chars()` reads them: no blank, no `+`, no separator,
 *        and no `0x`.
 * @param base The base of the digits, from `2` to `36`; `kDecimalBase` by
 *        default, `kHexadecimalBase` for hexadecimal.
 * @return The number, or `std::nullopt` unless the whole text is a number
 *         @p Number holds; an empty text is none.
 */
template <std::integral Number>
std::optional<Number> WholeNumber(std::string_view text, int base = kDecimalBase) {
  const char *const first = std::to_address(text.begin());
  const char *const last = std::to_address(text.end());
  Number number{};
  const std::from_chars_result result = std::from_chars(first, last, number, base);
  if (text.empty() || result.ec != std::errc{} || result.ptr != last) {
    return std::nullopt;
  }
  return number;
}

/**
 * @brief A number written in decimal, or in hexadecimal after `0x` or `0X`.
 * @tparam Number The type of the number: any integer type.
 * @param text The number: decimal digits with a `-` before them for a negative
 *        one, or `0x` or `0X` and hexadecimal digits in either case with no
 *        sign. A leading `0` is decimal, never octal.
 * @return The number, or `std::nullopt` for anything else: an empty text, a
 *         blank, a `+`, anything after the digits, `0x` without digits or
 *         after a `-`, and a number @p Number can't hold.
 */
template <std::integral Number>
std::optional<Number> DecimalOrHexNumber(std::string_view text) {
  if (!text.starts_with("0x") && !text.starts_with("0X")) {
    return WholeNumber<Number>(text);
  }
  text.remove_prefix(2);
  // from_chars takes a '-' in any base, and a hexadecimal number has none.
  if (text.empty() || std::isxdigit(static_cast<unsigned char>(text.front())) == 0) {
    return std::nullopt;
  }
  return WholeNumber<Number>(text, kHexadecimalBase);
}

}  // namespace prvsly

#endif  // PRVSLY_CORE_NUMBERS_WHOLE_NUMBER_HPP_
