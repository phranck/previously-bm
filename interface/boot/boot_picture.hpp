/**
 * @file boot_picture.hpp
 * @brief The boot screen drawn: the gradient over the whole picture, and the
 *        device and the wordmark laid over it at how much of them shows.
 *
 * Every pixel is worked out finer than RGB565 and dithered into it
 * (`core/picture/dither.hpp`), so neither the dark gradient nor the photo
 * shows steps. A part keeps the gradient's colors under it, worked out once
 * (`BackdropUnder()`), and is laid over them, so a fade draws only the part's
 * box each frame and its pixels come out as they would with the whole
 * picture drawn at once. Where the parts stand is
 * `core/boot/boot_layout.hpp`'s.
 *
 * Knows nothing of a board or a screen, so `boot_picture_test.cpp` tests it
 * on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_BOOT_BOOT_PICTURE_HPP_
#define PRVSLY_INTERFACE_BOOT_BOOT_PICTURE_HPP_

#include "core/boot/boot_layout.hpp"
#include "core/picture/resample.hpp"
#include "interface/nextstep/canvas.hpp"

#include <span>

namespace prvsly::boot {

/** @brief A part laid over the gradient: the device's photo or the wordmark,
 *         as large as it is drawn. */
struct Part {
  /// Where it stands on the picture, as large as its pixels; empty by
  /// default, which draws nothing.
  Box box;
  /// Its pixels, row after row, premultiplied, `box.width` times
  /// `box.height` of them; none by default. Any other count draws nothing.
  std::span<const av::FinePixel> pixels{};
  /// The gradient's colors under it, row after row, as many as its pixels
  /// (`BackdropUnder()`); none by default. Any other count draws nothing.
  std::span<const av::FineColor> under{};
};

/**
 * @brief Draws the gradient over the whole canvas.
 * @param canvas Where.
 * @param backdrop The gradient, prepared for the canvas's layout.
 */
void DrawBackdrop(nextstep::Canvas &canvas, const Backdrop &backdrop);

/**
 * @brief The gradient's colors in a box, which a part is laid over.
 * @param backdrop The gradient, prepared for the picture's layout.
 * @param box The box, any; its pixels past the picture's edges are
 *        worked out as well, though nothing draws them.
 * @param under Where the colors go, row after row, `box.width` times
 *        `box.height` of them; for another count nothing is written.
 */
void BackdropUnder(const Backdrop &backdrop, const Box &box, std::span<av::FineColor> under);

/**
 * @brief Draws a part over the gradient under it, in its box.
 * @param canvas Where; what falls outside it is left out.
 * @param part The part.
 * @param shown How much of it shows, `0`, none, which draws the gradient
 *        alone, to `1`, all; outside, the nearer end.
 */
void DrawPart(nextstep::Canvas &canvas, const Part &part, double shown);

}  // namespace prvsly::boot

#endif  // PRVSLY_INTERFACE_BOOT_BOOT_PICTURE_HPP_
