/**
 * @file megabytes.hpp
 * @brief Memory counted in megabytes of `1024 * 1024` bytes, as the admin shows the board's memory, its card and the emulator's RAM.
 *
 * The Pi's admin reads Circle's memory, the card's space and the RAM the
 * emulator allocates for the NeXT in these units
 * (`boards/raspberry-pi/admin/pi_board_source.cpp`,
 * `emulator/previous/machine/next_ram.cpp`). Pure, so `megabytes_test.cpp`
 * tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_MEMORY_MEGABYTES_HPP_
#define PRVSLY_CORE_MEMORY_MEGABYTES_HPP_

#include <algorithm>
#include <cstdint>
#include <limits>

namespace prvsly {

/// The bytes in a kilobyte: `1024`, as FatFs counts the card and as memory is counted.
inline constexpr std::uint64_t kBytesPerKilobyte = 1024;

/// The kilobytes in a megabyte: `1024`.
inline constexpr std::uint64_t kKilobytesPerMegabyte = 1024;

/// The bytes in a megabyte: `kBytesPerKilobyte * kKilobytesPerMegabyte`, which is `1048576`.
inline constexpr std::uint64_t kBytesPerMegabyte = kBytesPerKilobyte * kKilobytesPerMegabyte;

/**
 * @brief A count of bytes in whole megabytes.
 * @param bytes The bytes, from `0` up.
 * @return The whole megabytes in them, a part of one left out; `std::numeric_limits<std::uint32_t>::max()` for more megabytes than a `std::uint32_t` holds.
 */
[[nodiscard]] constexpr std::uint32_t WholeMegabytes(std::uint64_t bytes) {
  return static_cast<std::uint32_t>(std::min<std::uint64_t>(bytes / kBytesPerMegabyte, std::numeric_limits<std::uint32_t>::max()));
}

}  // namespace prvsly

#endif  // PRVSLY_CORE_MEMORY_MEGABYTES_HPP_
