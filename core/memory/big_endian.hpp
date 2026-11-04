/**
 * @file big_endian.hpp
 * @brief Numbers in a span of bytes, most significant byte first.
 *
 * The NeXT's disks are big endian: their labels, their UFS and the zone
 * files on them. These read and write a number at a place in a span, one
 * byte at a time, so the host's byte order and alignment don't matter, and
 * every byte is bounds-checked (`At()`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_MEMORY_BIG_ENDIAN_HPP_
#define PRVSLY_CORE_MEMORY_BIG_ENDIAN_HPP_

#include "core/memory/span_at.hpp"

#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly {

/// The bits of a byte: `8`.
inline constexpr unsigned kByteBits = 8;

/**
 * @brief Reads a number.
 * @tparam Number The number's type, an unsigned integer of up to 64 bits.
 * @param bytes The bytes.
 * @param place Where the number starts; the bytes must hold all of it from
 *        there, or the program stops (`At()`).
 * @return The number, the byte at @p place its most significant.
 */
template <typename Number>
[[nodiscard]] constexpr Number LoadBigEndian(std::span<const std::byte> bytes, std::size_t place) {
  std::uint64_t value = 0;
  for (std::size_t index = 0; index < sizeof(Number); ++index) {
    value = (value << kByteBits) | std::to_integer<std::uint64_t>(At(bytes, place + index));
  }
  return static_cast<Number>(value);
}

/**
 * @brief Writes a number.
 * @tparam Number The number's type, an unsigned integer of up to 64 bits.
 * @param bytes The bytes.
 * @param place Where the number starts; the bytes must have room for all of
 *        it from there, or the program stops (`At()`).
 * @param value The number, any; its most significant byte goes first.
 */
template <typename Number>
constexpr void StoreBigEndian(std::span<std::byte> bytes, std::size_t place, Number value) {
  for (std::size_t index = 0; index < sizeof(Number); ++index) {
    const std::size_t shift = (sizeof(Number) - 1 - index) * kByteBits;
    At(bytes, place + index) = static_cast<std::byte>(static_cast<std::uint64_t>(value) >> shift);
  }
}

}  // namespace prvsly

#endif  // PRVSLY_CORE_MEMORY_BIG_ENDIAN_HPP_
