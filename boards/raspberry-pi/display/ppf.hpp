/**
 * @file ppf.hpp
 * @brief The HVS's polyphase filter (PPF), as both boards' display lists
 *        use it.
 *
 * Whether a direction is scaled and whether the PPF can, the scaling mode
 * for an entry, and the PPF word for a scale. `display_list.hpp` and the
 * boards' `list_entry.cpp` build the entries from them.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PPF_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PPF_HPP_

#include <cstdint>

namespace kms {

/** @brief How one direction is scaled. */
enum class Scaling {
  /// Not at all: the source's pixels and the screen's are the same. The
  /// entry is unity in that direction and has no PPF word for it.
  None,
  /// By the PPF: the entry has its PPF word, and with vertical scaling the
  /// line buffer's start and a context word.
  Ppf,
  /// Shrunk by more than the PPF can, below 2/3: the plane can't be shown,
  /// and the picture falls back to the framebuffer.
  Unsupported,
};

/**
 * @brief How one direction is scaled.
 * @param src The source's pixels in that direction, any.
 * @param dst The pixels on the screen, any.
 * @return `Scaling::None` if they are the same; `Scaling::Ppf` if it
 *         enlarges, or shrinks to no less than 2/3; `Scaling::Unsupported`
 *         otherwise.
 */
Scaling ScalingFor(unsigned src, unsigned dst);

/**
 * @brief Control 0's scaling mode for a plane.
 * @param horizontal How it is scaled across.
 * @param vertical How it is scaled down.
 * @return The mode for both scaler channels' fields: `hvs::SclPpfBoth`,
 *         `0`, for both; `hvs::SclPpfHorizontal`, `4`, across only;
 *         `hvs::SclPpfVertical`, `5`, down only; `0` for neither, which
 *         `CtlUnity` then marks.
 */
std::uint32_t ScalingMode(Scaling horizontal, Scaling vertical);

/** @brief The steps a PPF takes. */
enum class PpfStep {
  /// Any step (HVS5): the Pi 4.
  Exact,
  /// An even step only (HVS6): the Pi 5. `PpfWord()` clears the step's
  /// lowest bit.
  Even,
};

/** @brief One direction's scale, for its PPF word. */
struct PpfScale {
  unsigned src;                  ///< The source's pixels in that direction; no default.
  unsigned dst;                  ///< The pixels on the screen, more than `0`; no default.
  /// `true` for sharp (nearest neighbour), which sets
  /// `hvs::PpfNoInterpolation`; `false` for smooth. No default.
  bool nearest;
  PpfStep step;                  ///< The steps the board's PPF takes; no default.
};

/**
 * @brief The PPF word for a scale.
 * @param scale The scale; `ScalingFor()` has to have said `Scaling::Ppf`
 *        for it, so its screen size is more than `0`.
 * @return The step in 16.16 fixed point, and an initial phase of -1/2
 *         pixel plus half a screen pixel's worth of source, plus half the
 *         step's rounding error, at most `63`/64; with `PPF_AGC` set, and
 *         `hvs::PpfNoInterpolation` for a sharp scale.
 */
std::uint32_t PpfWord(const PpfScale &scale);

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_PPF_HPP_
