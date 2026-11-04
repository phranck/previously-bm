/**
 * @file device_memory.cpp
 * @brief Writing the framebuffer: see `device_memory.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/picture/device_memory.hpp"

#include <cstring>

namespace av {

namespace {

/// One store: `8` bytes, a 64-bit register. An address the pairs are stored
/// at has to be a multiple of it.
constexpr std::size_t kWordBytes = sizeof(std::uint64_t);
/// One STP: `16` bytes, two words. A length the pairs store has to be a
/// multiple of it.
constexpr std::size_t kPairBytes = 2 * kWordBytes;

/**
 * @brief Whether bytes can be stored in aligned pairs.
 * @param address Where they start.
 * @param bytes How many there are.
 * @return `true` if the start is on `8` bytes and the length a whole number
 *         of `16`-byte pairs; `false` otherwise.
 */
bool PairAligned(const std::byte *address, std::size_t bytes) {
  return reinterpret_cast<std::uintptr_t>(address) % kWordBytes == 0 &&  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the alignment is the address's
         bytes % kPairBytes == 0;
}

/**
 * @brief One 8-byte word of a row.
 * @param row The row.
 * @param offset The word's first byte; at least `8` bytes have to follow it.
 * @return The word; read byte by byte, so the row's own type doesn't matter.
 */
std::uint64_t WordAt(std::span<const std::byte> row, std::size_t offset) {
  std::uint64_t word = 0;
  std::memcpy(&word, row.subspan(offset, kWordBytes).data(), kWordBytes);
  return word;
}

/**
 * @brief Stores two 8-byte words with one STP.
 * @param destination Where, on 8 bytes, in Device memory.
 * @param first The word at @p destination.
 * @param second The word after it.
 */
void StorePair(std::byte *destination, std::uint64_t first, std::uint64_t second) {
  asm volatile("stp %x0, %x1, [%2]" : : "r"(first), "r"(second), "r"(destination) : "memory");
}

}  // namespace

void CopyToDevice(std::span<std::byte> destination, std::span<std::byte> source, std::uint64_t or_mask) {
  if (!PairAligned(destination.data(), source.size_bytes())) {
    if (or_mask != 0) {
      for (std::size_t offset = 0; offset + kWordBytes <= source.size(); offset += kWordBytes) {
        const std::uint64_t word = WordAt(source, offset) | or_mask;
        std::memcpy(source.subspan(offset, kWordBytes).data(), &word, kWordBytes);
      }
    }
    std::memcpy(destination.data(), source.data(), source.size());
    return;
  }
  for (std::size_t offset = 0; offset < source.size(); offset += kPairBytes) {
    StorePair(destination.subspan(offset, kPairBytes).data(), WordAt(source, offset) | or_mask,
              WordAt(source, offset + kWordBytes) | or_mask);
  }
}

void FillDevice(std::span<std::byte> destination, std::uint64_t word) {
  if (!PairAligned(destination.data(), destination.size())) {
    std::memset(destination.data(), 0, destination.size());
    return;
  }
  for (std::size_t offset = 0; offset < destination.size(); offset += kPairBytes) {
    StorePair(destination.subspan(offset, kPairBytes).data(), word, word);
  }
}

}  // namespace av
