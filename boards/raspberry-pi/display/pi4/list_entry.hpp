/**
 * @file list_entry.hpp
 * @brief The BCM2711 HVS's display list entry for one RGB plane.
 *
 * Builds the entry (`display_list.hpp`) with what the fifth generation
 * HVS adds: control 0's expansion bits, sizes as they are, the address
 * between two context words, the size field leaving out the end word.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI4_LIST_ENTRY_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI4_LIST_ENTRY_HPP_

#include "boards/raspberry-pi/display/display_list.hpp"
#include "boards/raspberry-pi/display/memory_areas.hpp"

#include <cstdint>
#include <optional>

namespace kms {

/// A plane on the BCM2711: its first pixel at a 32-bit bus address
/// (`Display::HvsAddress`).
using Plane = PlaneOf<std::uint32_t>;

/// Where a plane's line buffer and kernel are; the BCM2711 needs nothing
/// else.
using PlaneMemory = ScalingMemory;

/**
 * @brief The line buffer memory a plane needs.
 *
 * `Display::Fits()` holds it to 28 Ki words, `Hvs::Show()` to what is left
 * of line buffer memory.
 *
 * @param plane The plane.
 * @return Its words: 16 bytes a source pixel, rounded up to 128 bytes, then
 *         to a multiple of `64` words; `0` without vertical scaling.
 */
unsigned LbmWords(const Plane &plane);

/**
 * @brief Where a plane's line buffer goes in line buffer memory.
 *
 * The kernel's planes take the words from `32768` on (`kKernelLbmBase` in
 * `list_entry.cpp`), the firmware's those below. Within them a plane takes
 * the highest stretch clear of the other HDMI output's plane, so with a
 * picture on each output the two line buffers never overlap.
 *
 * @param words The plane's words, more than `0` (`LbmWords()`).
 * @param other The other output's plane's line buffer; of size `0` while
 *        there is none (`Hvs::Show()`).
 * @return Its first word; `std::nullopt` if there is no room, and the plane
 *         then isn't shown.
 */
std::optional<unsigned> PlaneLbmBase(unsigned words, const Area &other);

/**
 * @brief A list showing one plane.
 * @param plane The plane.
 * @param memory Where its line buffer and kernel are; `{}` for a trial
 *        list, as `Display::Fits()` builds.
 * @return The plane's entry and the list's end word, up to `18` words;
 *         `std::nullopt` if the plane can't be shown: a side of `0`, a size
 *         or x position over `8191`, a y position over `4095`, or shrunk by
 *         more than the PPF can.
 */
std::optional<DisplayList> BuildList(const Plane &plane, const PlaneMemory &memory);

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PI4_LIST_ENTRY_HPP_
