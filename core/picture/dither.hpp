/**
 * @file dither.hpp
 * @brief Colors finer than RGB565 put into RGB565 pixels by ordered
 *        dithering, so a smooth gradient shows no steps.
 *
 * RGB565 has `32` levels of red and blue and `64` of green. A dark gradient
 * such as `#111111` to `#232323` spans `3` levels of red and blue and `5` of
 * green, so a pixel rounded to its nearest level draws rings, each with a
 * color cast where green steps apart from red and blue. `Dithered565()`
 * takes each channel to the level below or the level above, as an 8 by 8
 * Bayer matrix says for the pixel's place, so that the two levels mix in the
 * share the color lies between them. A pixel drawn again at the same place
 * comes out the same, so a picture redrawn in part shows no seam.
 *
 * The boot screen draws its gradient and its photos so
 * (`interface/boot/boot_picture.hpp`). Pure computation, the host tests
 * (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PICTURE_DITHER_HPP_
#define PRVSLY_CORE_PICTURE_DITHER_HPP_

#include <cstdint>

namespace av {

/// The bits below a fine channel's whole value: `8`, so a fine channel is a
/// byte's value times `256` and `0x2300` is exactly `0x23`.
inline constexpr unsigned kFineBits = 8;
/// A byte's largest value as a fine channel: `0xFF00`, a channel at full.
/// The values above it, to `0xFFFF`, count as full too.
inline constexpr std::uint32_t kFineFull = 0xFF00U;

/**
 * @brief A color whose channels are finer than a byte's, as a gradient or a
 *        resized photo has them between two of a byte's values.
 */
struct FineColor {
  /// Red, a byte's value times `256` plus the fraction between it and the
  /// next, `0` to `kFineFull` for `0` to `255`; `0` by default.
  std::uint16_t red = 0;
  std::uint16_t green = 0;  ///< Green, likewise; `0` by default.
  std::uint16_t blue = 0;   ///< Blue, likewise; `0` by default.
};

/** @brief A pixel's place on the screen, which picks its place in the
 *         Bayer matrix. */
struct Place {
  int column = 0;  ///< Its column, any; only its lowest `3` bits count; `0` by default.
  int row = 0;     ///< Its row, likewise; `0` by default.
};

/**
 * @brief A fine color as the RGB565 pixel for its place.
 *
 * Each channel's level is its value times its largest level over `255`, as
 * `Rgb565ToArgb()` shows a level back as nearly that many 255ths. The share
 * past the level below takes the level above at that share of the places of
 * an 8 by 8 Bayer matrix. A color that lies on a level draws that level
 * everywhere.
 *
 * @param color The color.
 * @param place The pixel's place.
 * @return The pixel: red in bits 15:11, green in 10:5, blue in 4:0.
 */
[[nodiscard]] std::uint16_t Dithered565(FineColor color, Place place);

}  // namespace av

#endif  // PRVSLY_CORE_PICTURE_DITHER_HPP_
