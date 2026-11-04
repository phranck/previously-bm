/**
 * @file hex_text.hpp
 * @brief Bytes as lower-case hexadecimal text, and back.
 *
 * The admin's password file keeps a salt and a hash this way, and a session's
 * identifier in its cookie is one. The reading is as strict as the writing:
 * lower-case digits only, and exactly two for each byte. Pure, so
 * `hex_text_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_TEXT_HEX_TEXT_HPP_
#define PRVSLY_CORE_TEXT_HEX_TEXT_HPP_

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly {

/// The hexadecimal digits that write one byte: `2`, one for each of its halves. A text of `n` bytes is `n * kHexDigitsPerByte` characters long.
inline constexpr std::size_t kHexDigitsPerByte = 2;

/**
 * @brief Writes bytes as hexadecimal digits.
 * @param bytes Any bytes, also none.
 * @param out Where the digits go: exactly `kHexDigitsPerByte * bytes.size()` characters, no terminating NUL.
 * @return `true` if they are written, each byte as two digits from `0123456789abcdef`;
 *         `false` if @p out has another size, with @p out untouched.
 */
[[nodiscard]] bool WriteHex(std::span<const std::uint8_t> bytes, std::span<char> out);

/**
 * @brief Reads hexadecimal digits into bytes.
 * @param text The digits: exactly `kHexDigitsPerByte * out.size()` characters from `0123456789abcdef`.
 * @param out Where the bytes go.
 * @return `true` if they are read; `false` for a text of another length or with
 *         any other character, with @p out untouched.
 */
[[nodiscard]] bool ReadHex(std::string_view text, std::span<std::uint8_t> out);

}  // namespace prvsly

#endif  // PRVSLY_CORE_TEXT_HEX_TEXT_HPP_
