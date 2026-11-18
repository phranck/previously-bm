/**
 * @file resample.hpp
 * @brief A picture resized to any size, smoothly, or enlarged by a whole
 *        multiple, pixel for pixel, its pixels kept finer than a byte and
 *        premultiplied by their opacity for laying over another.
 *
 * Each pixel of the result weighs the source's pixels around the place it
 * covers by a tent: as wide as one source pixel where the picture grows,
 * which blends the two neighbors on either side, and as wide as the source
 * pixels one result pixel covers where it shrinks, so every source pixel
 * counts. Colors are weighed premultiplied, so a transparent pixel's color
 * never bleeds into its neighbors. At the source's own size the result is the
 * source.
 *
 * The boot screen resizes its photo of the NeXT so, and enlarges its
 * wordmark, whose pixel font wants every pixel square
 * (`interface/boot/boot_front.cpp`). Pure computation, the host tests
 * (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PICTURE_RESAMPLE_HPP_
#define PRVSLY_CORE_PICTURE_RESAMPLE_HPP_

#include "core/picture/dither.hpp"

#include <cstdint>
#include <span>

namespace av {

/**
 * @brief A picture of `0xAARRGGBB` pixels, its opacity in the top byte and
 *        its color not premultiplied, rows from the top, as the kit's
 *        pictures are (`scripts/build/kit_pictures.py`).
 */
struct ArgbPicture {
  int width = 0;   ///< Its columns, from `1` up; `0` by default, nothing.
  int height = 0;  ///< Its rows, likewise; `0` by default.
  /// Its pixels, `width` times `height`; none by default.
  std::span<const std::uint32_t> pixels{};
};

/**
 * @brief A pixel finer than a byte, its color premultiplied by its opacity,
 *        ready to be laid over another.
 */
struct FinePixel {
  /// Its color times its opacity, each channel as `FineColor`'s, never above
  /// `alpha`; black by default.
  FineColor color{};
  /// Its opacity, `0`, none, to `kFineFull`, whole; `0` by default.
  std::uint16_t alpha = 0;
};

/**
 * @brief Resizes a picture.
 * @param from The picture. One whose pixels aren't `width` times `height`,
 *        or with a side below `1`, gives nothing.
 * @param to Where the result goes, row after row, @p to_width times
 *        @p to_height pixels.
 * @param to_width The result's columns, from `1` up.
 * @param to_height Its rows, from `1` up.
 * @return `true` once @p to holds the result; `false` for a picture or a
 *         size it can't take, for a @p to of another size, and without the
 *         memory for the step between the two directions, with @p to left as
 *         it was.
 */
[[nodiscard]] bool Resample(const ArgbPicture &from, std::span<FinePixel> to, int to_width, int to_height);

/**
 * @brief Enlarges a picture by a whole multiple, each of its pixels drawn as
 *        a square of that side, as `image-rendering: pixelated` draws a
 *        pixel font.
 * @param from The picture. One whose pixels aren't `width` times `height`,
 *        or with a side below `1`, gives nothing.
 * @param scale The multiple, from `1` up.
 * @param to Where the result goes, row after row, `width` times @p scale by
 *        `height` times @p scale pixels, each premultiplied.
 * @return `true` once @p to holds the result; `false` for a picture or a
 *         multiple it can't take and for a @p to of another size, with @p to
 *         left as it was.
 */
[[nodiscard]] bool Enlarge(const ArgbPicture &from, int scale, std::span<FinePixel> to);

}  // namespace av

#endif  // PRVSLY_CORE_PICTURE_RESAMPLE_HPP_
