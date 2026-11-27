/**
 * @file recording.hpp
 * @brief The header of a recording: what whoever reads the cores' records has to know first.
 *
 * A recording is this header and then each core's records (`records.hpp`), core 0's first, as the words lie in
 * memory. The header says which kernel made it, how fast the clock of the records' times counts, how often a
 * core was sampled, how many words each core's records take and how many records each core gave up, and the
 * names of the marks, so a reader keeps no list of its own.
 *
 * Every number is little-endian, as the records' words are on the Pi. The layout:
 *
 * - `0`: the four characters `PRVP` (`kMagic`).
 * - `4`: the format's version, 32 bits (`kFormatVersion`).
 * - `8`: the header's length in bytes, 32 bits, which is where core 0's records begin.
 * - `12`: the number of cores, 32 bits.
 * - `16`: the number of marks, 32 bits.
 * - `20`: the sampling period in microseconds, 32 bits.
 * - `24`: the clock's frequency in counts a second, 64 bits.
 * - `32`: the kernel's commit, `kTextBytes` characters.
 * - `64`: the board's name, `kTextBytes` characters.
 * - `96`: for each core `kCoreBytes` bytes: the words it wrote, 64 bits, the records it gave up, 64 bits, the
 *   words of its records in this recording, 32 bits, and the emulated CPU its samples name (`GuestCpu`), 32 bits.
 * - Then each mark's name, `kTextBytes` characters, in the order of the marks' identifiers.
 *
 * A text shorter than its field is followed by `NUL` characters, and a longer one is cut to the field.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PROFILER_RECORDING_HPP_
#define PRVSLY_CORE_PROFILER_RECORDING_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly::profiler {

/** @brief The emulated CPU whose program counter a core's samples hold. */
enum class GuestCpu : std::uint32_t {
  None = 0,  ///< The core runs no emulated CPU, and its samples hold `0` there.
  M68k = 1,  ///< The NeXT's m68k.
  I860 = 2,  ///< The NeXTdimension's i860.
};

/** @brief What the header says of one core's records. */
struct CoreFigures {
  /// The words of every record the core wrote since the recording began, those it gave up included; `0` by
  /// default.
  std::uint64_t words_written = 0;
  /// The records that gave way to newer ones, because the core's ring was full; `0` by default.
  std::uint64_t records_overwritten = 0;
  /// The words of the core's records in this recording; `0` by default. The next core's records begin after
  /// them.
  std::uint32_t words_held = 0;
  /// The emulated CPU its samples name; `GuestCpu::None` by default.
  GuestCpu guest = GuestCpu::None;
};

/** @brief What a header holds. The texts and lists are the caller's, and outlive the call that writes them. */
struct Header {
  /// The kernel's commit, as its banner names it; empty by default.
  std::string_view commit;
  /// The board's name, such as `"Raspberry Pi 5"`; empty by default.
  std::string_view board;
  /// How many counts a second the clock of the records' times makes; `0` by default.
  std::uint64_t clock_hz = 0;
  /// The time between two samples of a core, in microseconds; `0` by default.
  std::uint32_t period_us = 0;
  /// Each core's figures, core 0's first; none by default.
  std::span<const CoreFigures> cores;
  /// The marks' names, in the order of their identifiers; none by default.
  std::span<const std::string_view> marks;
};

/// The characters a recording begins with: `PRVP`.
inline constexpr std::array<char, 4> kMagic = {'P', 'R', 'V', 'P'};
/// The version of the layout this file describes: `1`. A reader refuses any other.
inline constexpr std::uint32_t kFormatVersion = 1;
/// The time between two samples of a core where a start names none: `1000` microseconds.
inline constexpr std::uint32_t kPeriodDefaultUs = 1000;
/// The shortest time between two samples a start takes: `100` microseconds.
inline constexpr std::uint32_t kPeriodMinUs = 100;
/// The longest time between two samples a start takes: `100000` microseconds.
inline constexpr std::uint32_t kPeriodMaxUs = 100000;
/// The bytes of a text in the header, the commit, the board and each mark's name: `32`.
inline constexpr std::size_t kTextBytes = 32;
/// The bytes of the header before the cores' figures: `96`, the magic, five numbers of 32 bits, the clock's
/// frequency and two texts.
inline constexpr std::size_t kFixedBytes =
    kMagic.size() + 5 * sizeof(std::uint32_t) + sizeof(std::uint64_t) + 2 * kTextBytes;
/// The bytes of one core's figures: `24`, two numbers of 64 bits and two of 32.
inline constexpr std::size_t kCoreBytes = 2 * sizeof(std::uint64_t) + 2 * sizeof(std::uint32_t);

/**
 * @brief How long a header is.
 * @param cores How many cores it names.
 * @param marks How many marks it names.
 * @return Its length in bytes.
 */
constexpr std::size_t HeaderBytes(std::size_t cores, std::size_t marks) {
  return kFixedBytes + cores * kCoreBytes + marks * kTextBytes;
}

/**
 * @brief Writes a header.
 * @param header What it holds.
 * @param out Where it goes.
 * @return The bytes written, `HeaderBytes()` of its cores and marks; `0`, with nothing written, where `out` is
 *         shorter than that.
 */
std::size_t WriteHeader(const Header &header, std::span<std::byte> out);

}  // namespace prvsly::profiler

#endif  // PRVSLY_CORE_PROFILER_RECORDING_HPP_
