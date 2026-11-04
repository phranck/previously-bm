/**
 * @file list_entry.hpp
 * @brief The BCM2712 HVS's display list entries: the kernel's plane, and
 *        reading the firmware's.
 *
 * Builds the entry for one RGB plane (`display_list.hpp`) with what the
 * sixth generation HVS adds: control 0's alpha mask on stepping D, sizes
 * less one, the prefetch buffer and a 40-bit address in the pointer words,
 * and an end word inside the entry. Reads the entries of a list already in
 * display list memory (the firmware's), to find the memory they use.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_LIST_ENTRY_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_LIST_ENTRY_HPP_

#include "boards/raspberry-pi/display/display_list.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace kms {

/// A plane on the BCM2712: its first pixel at a 40-bit address
/// (`Display::HvsAddress`).
using Plane = PlaneOf<std::uint64_t>;

/** @brief Where a plane's share of the HVS's memories is. */
struct PlaneMemory {
  /// The prefetch buffer's handle, `0` to `31`; `0` by default. `Hvs` gives
  /// the highest the firmware's lists leave.
  unsigned upm_handle = 0;
  /// The prefetch buffer's start, in 256-byte units, up to `8191`; `0` by
  /// default.
  unsigned upm_base = 0;
  /// The line buffer, in blocks, and the filter kernel; the line buffer is
  /// `0` without vertical scaling.
  ScalingMemory scaling;
};

/**
 * @brief The prefetch memory a plane needs, as Linux's `vc6_upm_size()`
 *        works it out: two lines, each the pitch plus 62 bytes rounded down
 *        to a multiple of 32 bytes.
 * @param pitch The plane's bytes a line.
 * @return Its units of 256 bytes, rounded up; `Hvs::Show()` looks for this
 *         many free.
 */
unsigned UpmUnitsFor(unsigned pitch);

/**
 * @brief The line buffer memory a plane needs, as Linux's
 *        `vc4_lbm_channel_size()`: the narrower of source and screen, in
 *        fours, 4 words a component for 3 components, 128 words a block.
 * @param plane The plane.
 * @return Its blocks, rounded up; `0` without vertical scaling.
 */
unsigned LbmBlocksFor(const Plane &plane);

/**
 * @brief A list showing one plane.
 * @param plane The plane.
 * @param memory Where its share of the HVS's memories is; `{}` for a trial
 *        list, as `Display::Fits()` builds.
 * @param stepping_d `true` for the HVS's stepping D, with its alpha mask and
 *        control 2; `false` for C.
 * @return The plane's entry, its own end word, and the list's end word:
 *         `10` words unscaled, up to `19` scaled; `std::nullopt` if the
 *         plane can't be shown: a side of `0`, a size over `8192`, a
 *         position over `8191`, a pitch over `131071`, a prefetch handle or
 *         base out of range, an address over 40 bits, or shrunk by more
 *         than the PPF can.
 */
std::optional<DisplayList> BuildList(const Plane &plane, const PlaneMemory &memory, bool stepping_d);

/** @brief What one entry of an existing list uses. */
struct EntryUse {
  unsigned words = 0;            ///< The entry's length, `9` to `63`; `0` by default.
  bool has_upm = false;          ///< It uses prefetch memory: always `true` once read; `false` by default.
  unsigned upm_handle = 0;       ///< Its prefetch handle, `0` to `31`; `0` by default.
  unsigned upm_base = 0;         ///< Its prefetch buffer's start, in units; `0` by default.
  unsigned upm_units = 0;        ///< Its prefetch buffer's units, from its pitch; `0` by default.
  /// It uses line buffer memory: `true` for vertical PPF scaling with room
  /// for the line buffer's word; `false` by default.
  bool has_lbm = false;
  unsigned lbm = 0;              ///< Its line buffer's start, in blocks; `0` by default.
  /// Its line buffer's blocks, or more: counted for 4 components and one
  /// spare block, as the firmware's plane may have alpha; `0` by default.
  unsigned lbm_blocks = 0;
  std::uint64_t address = 0;     ///< Its first pixel, as the HVS reads it; `0` by default.
  unsigned pitch = 0;            ///< Its bytes a line; `0` by default.
};

/// The most words of an existing entry `ReadEntry()` looks at: `64`, more
/// than the `63` control 0's size can name. `Hvs::NoteFirmwareList()` hands
/// it this many at a time, or fewer at the end of display list memory.
constexpr std::size_t kMaxEntryWords = 64;

/**
 * @brief Reads one entry of an existing list, laid out as an RGB plane's.
 * @param words The list's words from the entry's start on, any number; up
 *        to `kMaxEntryWords` are looked at.
 * @return What it uses; `std::nullopt` at the list's end, for none, or if
 *         the entry doesn't make sense: a size below `9` or past the words
 *         given.
 */
std::optional<EntryUse> ReadEntry(std::span<const std::uint32_t> words);

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI5_LIST_ENTRY_HPP_
