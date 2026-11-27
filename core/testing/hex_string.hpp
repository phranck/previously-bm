/**
 * @file hex_string.hpp
 * @brief Bytes as a lower-case hexadecimal `std::string`, for a test to compare.
 *
 * A host test compares a key or a digest with the text a reference gives. The
 * kernel's sources write the digits with `WriteHex` into a buffer of their
 * own, so only the tests need them as a `std::string`, and this lives with
 * the tests.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_TESTING_HEX_STRING_HPP_
#define PRVSLY_CORE_TESTING_HEX_STRING_HPP_

#include "core/text/hex_text.hpp"

#include <cstdint>
#include <span>
#include <string>

namespace prvsly::test {

/**
 * @brief Writes bytes as lower-case hexadecimal.
 * @param bytes Any bytes, also none.
 * @return Two digits for each byte.
 */
[[nodiscard]] inline std::string HexString(std::span<const std::uint8_t> bytes) {
  std::string text(bytes.size() * 2, '\0');
  static_cast<void>(WriteHex(bytes, text));  // the string has exactly the size WriteHex asks for
  return text;
}

}  // namespace prvsly::test

#endif  // PRVSLY_CORE_TESTING_HEX_STRING_HPP_
