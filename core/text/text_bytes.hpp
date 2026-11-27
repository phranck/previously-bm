/**
 * @file text_bytes.hpp
 * @brief A text seen as bytes, and bytes seen as a text.
 *
 * Passwords, salts and keys are bytes to the crypto and characters to
 * everything else. This is the one place that says they are the same memory.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_TEXT_TEXT_BYTES_HPP_
#define PRVSLY_CORE_TEXT_TEXT_BYTES_HPP_

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly {

/**
 * @brief The bytes of a text.
 * @param text Any text, also empty.
 * @return A view of the same memory; it lives as long as @p text's characters do.
 */
[[nodiscard]] inline std::span<const std::uint8_t> BytesOfText(std::string_view text) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): characters are bytes
  return {reinterpret_cast<const std::uint8_t *>(text.data()), text.size()};
}

/**
 * @brief The characters of some bytes.
 * @param bytes Any bytes, also none.
 * @return A view of the same memory; it lives as long as @p bytes do.
 */
[[nodiscard]] inline std::string_view TextOfBytes(std::span<const std::uint8_t> bytes) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): bytes are characters
  return {reinterpret_cast<const char *>(bytes.data()), bytes.size()};
}

/**
 * @brief Bytes to be filled, as characters to be filled, for a reader that writes characters into them.
 * @param bytes Any bytes, also none.
 * @return A view of the same memory; it lives as long as @p bytes do.
 */
[[nodiscard]] inline std::span<char> CharsOfBytes(std::span<std::byte> bytes) {
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): bytes are characters
  return {reinterpret_cast<char *>(bytes.data()), bytes.size()};
}

}  // namespace prvsly

#endif  // PRVSLY_CORE_TEXT_TEXT_BYTES_HPP_
