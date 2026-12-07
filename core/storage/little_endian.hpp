/**
 * @file little_endian.hpp
 * @brief Reads and writes the little endian numbers of an MBR and a FAT32 file system in a sector's bytes.
 *
 * `card_partition.cpp` reads and writes the card's sectors with them, and `memory_card.cpp` formats its test card.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_STORAGE_LITTLE_ENDIAN_HPP_
#define PRVSLY_CORE_STORAGE_LITTLE_ENDIAN_HPP_

#include <concepts>
#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly {

/// The bits in a byte: `8`.
inline constexpr unsigned kLittleEndianByteBits = 8;

/**
 * @brief A little endian number in a sector.
 * @tparam Value The number's type, whose size is the field's bytes.
 * @param bytes The sector.
 * @param at The field's first byte, which leaves room for the field in `bytes`.
 * @return The number.
 */
template <std::unsigned_integral Value>
[[nodiscard]] Value GetLittleEndian(std::span<const std::uint8_t> bytes, std::size_t at) {
  const std::span<const std::uint8_t> field = bytes.subspan(at, sizeof(Value));
  std::uint64_t value = 0;
  for (auto byte = field.rbegin(); byte != field.rend(); ++byte) {
    value = (value << kLittleEndianByteBits) | std::uint64_t{*byte};
  }
  return static_cast<Value>(value);
}

/**
 * @brief Writes a little endian number into a sector.
 * @tparam Value The number's type, whose size is the field's bytes.
 * @param bytes The sector.
 * @param at The field's first byte, which leaves room for the field in `bytes`.
 * @param value The number.
 */
template <std::unsigned_integral Value>
void PutLittleEndian(std::span<std::uint8_t> bytes, std::size_t at, Value value) {
  std::uint64_t rest = value;
  for (std::uint8_t &byte : bytes.subspan(at, sizeof(Value))) {
    byte = static_cast<std::uint8_t>(rest);
    rest >>= kLittleEndianByteBits;
  }
}

}  // namespace prvsly

#endif  // PRVSLY_CORE_STORAGE_LITTLE_ENDIAN_HPP_
