/**
 * @file base64.hpp
 * @brief Bytes as base64 text, the standard alphabet of RFC 4648 section 4 with padding.
 *
 * The admin hands a cover picture to the page as a `data:` address this way.
 * Pure, so `base64_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_TEXT_BASE64_HPP_
#define PRVSLY_CORE_TEXT_BASE64_HPP_

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace prvsly {

/// The bytes one group of base64 characters writes: `3`.
inline constexpr std::size_t kBase64GroupBytes = 3;

/// The characters one group of `kBase64GroupBytes` bytes takes: `4`, the last ones `=` where the bytes run out.
inline constexpr std::size_t kBase64GroupCharacters = 4;

/**
 * @brief The characters base64 takes for some bytes.
 * @param bytes How many bytes, `0` or more.
 * @return `kBase64GroupCharacters` for each started group of `kBase64GroupBytes`, `0` for none.
 */
[[nodiscard]] constexpr std::size_t Base64Length(std::size_t bytes) {
  return (bytes + kBase64GroupBytes - 1) / kBase64GroupBytes * kBase64GroupCharacters;
}

/**
 * @brief Writes bytes as base64.
 * @param bytes Any bytes, also none.
 * @return `Base64Length(bytes.size())` characters from `A` to `Z`, `a` to `z`, `0` to `9`, `+` and `/`, padded with `=`;
 *         empty for no bytes.
 */
[[nodiscard]] std::string Base64Encoded(std::span<const std::uint8_t> bytes);

}  // namespace prvsly

#endif  // PRVSLY_CORE_TEXT_BASE64_HPP_
