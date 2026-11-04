/**
 * @file display_list.hpp
 * @brief A display list entry for one RGB plane, as both boards' HVS build
 *        it.
 *
 * Both HVS generations lay an RGB plane's entry out alike: control 0,
 * position 0, control 2, the size on screen if scaled, the source's size,
 * the pointer words, the pitch, and, if scaled, the line buffer's start,
 * the PPF words and the filter kernels. What differs (control 0's extra
 * bits, how sizes and pointers are written, how the entry ends) is in each
 * board's `list_entry.cpp`; what they share is here.
 *
 * Source: the behaviour of the Linux vc4 display driver.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_DISPLAY_LIST_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_DISPLAY_LIST_HPP_

#include "boards/raspberry-pi/display/hvs_fields.hpp"
#include "boards/raspberry-pi/display/ppf.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace kms {

/// The most words of a list the kernel builds: `24`, one scaled entry and
/// the end. A list slot holds `32` (`ListRegion::kSlotWords`).
constexpr std::size_t kMaxListWords = 24;
/// Control 0 is an entry's first word: word `0`, whose size field the
/// boards fill in once the entry is built.
constexpr std::size_t kControl0Word = 0;

/** @brief A display list as the kernel builds it. */
struct DisplayList {
  /// The words, up to `kMaxListWords`; all `0` at the start.
  std::array<std::uint32_t, kMaxListWords> words{};
  /// How many are used, from `0` to `kMaxListWords`; `0` at the start.
  std::size_t count = 0;

  /**
   * @brief Appends a word.
   * @param word The word, any.
   */
  void Add(std::uint32_t word) { words.at(count++) = word; }
};

/**
 * @brief One RGB plane: 32-bit `0xAARRGGBB` pixels in memory, placed and
 *        scaled on the screen.
 *
 * The double buffering fills it from the picture's layout (`frames.hpp`),
 * and each board's `BuildList()` turns it into a list. Every field is `0` or
 * `false` by default.
 *
 * @tparam Address The type of the first pixel's address as the board's HVS
 *         reads it: 32 bits on the Pi 4, 64 on the Pi 5.
 */
template <typename Address>
struct PlaneOf {
  Address address = 0;           ///< The first pixel, as the HVS reads it; `0` until a frame is drawn.
  unsigned pitch = 0;            ///< Bytes from one source line to the next, a multiple of `64`.
  unsigned src_width = 0;        ///< The source's pixels a line.
  unsigned src_height = 0;       ///< The source's lines.
  unsigned left = 0;             ///< Where it starts on the screen, from the left.
  unsigned top = 0;              ///< Where it starts on the screen, from the top.
  unsigned width = 0;            ///< Its width on the screen.
  unsigned height = 0;           ///< Its height on the screen.
  /// `true` to scale sharp (nearest neighbour), with the sharp kernel and no
  /// interpolation; `false` to scale smooth. `Pi4Video` asks for sharp at a
  /// whole multiple of the view's height.
  bool nearest = false;
};

/** @brief Where a scaled plane's line buffer and filter kernel are. */
struct ScalingMemory {
  /// The line buffer's start, for vertical scaling; `0` by default, as for a
  /// trial list.
  std::uint32_t lbm = 0;
  /// The filter kernel's first word in display list memory: the region's
  /// smooth or sharp kernel; `0` by default.
  std::uint32_t kernel = 0;
};

/** @brief How a plane is scaled in each direction. */
struct PlaneScaling {
  Scaling horizontal = Scaling::None;  ///< Across; `Scaling::None` by default.
  Scaling vertical = Scaling::None;    ///< Down; `Scaling::None` by default.

  /**
   * @brief Whether the plane is shown as it is.
   * @return `true` if neither direction is scaled, and the entry has no
   *         scaling words; `false` otherwise.
   */
  [[nodiscard]] bool Unity() const { return horizontal == Scaling::None && vertical == Scaling::None; }

  /**
   * @brief Control 0's bits both HVS generations share for the plane.
   * @return Valid, ARGB order, RGBA8888, unity or the scaling mode in both
   *         scaler channels.
   */
  [[nodiscard]] std::uint32_t Control0() const {
    const std::uint32_t mode = ScalingMode(horizontal, vertical);
    return hvs::CtlValid | Put(hvs::CtlOrder, hvs::OrderArgb) | Put(hvs::CtlFormat, hvs::FormatRgba8888) |
           (Unity() ? hvs::CtlUnity : 0) | Put(hvs::CtlScl0, mode) | Put(hvs::CtlScl1, mode);
  }
};

/**
 * @brief How a plane is scaled.
 * @param plane The plane.
 * @return Its scaling, or `std::nullopt` if the PPF can't scale it so: a
 *         side shrunk below 2/3, and the board's list then isn't built.
 */
template <typename Address>
std::optional<PlaneScaling> ScalingOf(const PlaneOf<Address> &plane) {
  const PlaneScaling scaling{.horizontal = ScalingFor(plane.src_width, plane.width),
                             .vertical = ScalingFor(plane.src_height, plane.height)};
  if (scaling.horizontal == Scaling::Unsupported || scaling.vertical == Scaling::Unsupported) {
    return std::nullopt;
  }
  return scaling;
}

/**
 * @brief Appends the words that end a scaled plane's entry.
 *
 * The line buffer's start with vertical scaling, the horizontal PPF word,
 * the vertical PPF word and its context word, and the filter kernel for
 * each PPF of both scaler channels. Nothing for a plane shown as it is.
 *
 * @param list The list the entry is built in, with room for up to `8` more
 *        words.
 * @param plane The plane.
 * @param scaling How it is scaled.
 * @param memory Where its line buffer and kernel are.
 * @param step The step the board's PPF takes: `PpfStep::Exact` on the Pi 4,
 *        `PpfStep::Even` on the Pi 5.
 */
template <typename Address>
void AddScalingWords(DisplayList &list, const PlaneOf<Address> &plane, const PlaneScaling &scaling,
                     const ScalingMemory &memory, PpfStep step) {
  if (scaling.Unity()) {
    return;
  }
  if (scaling.vertical == Scaling::Ppf) {
    list.Add(memory.lbm);
  }
  if (scaling.horizontal == Scaling::Ppf) {
    list.Add(PpfWord({.src = plane.src_width, .dst = plane.width, .nearest = plane.nearest, .step = step}));
  }
  if (scaling.vertical == Scaling::Ppf) {
    list.Add(PpfWord({.src = plane.src_height, .dst = plane.height, .nearest = plane.nearest, .step = step}));
    list.Add(hvs::Context);
  }
  for (unsigned word = 0; word < hvs::KernelWordsPerEntry; word++) {
    list.Add(Put(hvs::KernelOffset, memory.kernel));
  }
}

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_DISPLAY_LIST_HPP_
