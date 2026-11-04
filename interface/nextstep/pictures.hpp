/**
 * @file pictures.hpp
 * @brief The admin's pictures, laid on a canvas as a browser lays a
 *        background image.
 *
 * The pictures are the admin's own files (`prvsly_kit_pictures.hpp`,
 * `scripts/build/kit_pictures.py`), each pixel covering what is under it by
 * its opacity.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_NEXTSTEP_PICTURES_HPP_
#define PRVSLY_INTERFACE_NEXTSTEP_PICTURES_HPP_

#include "host/system.h"
#include "interface/nextstep/canvas.hpp"

#include "prvsly_kit_pictures.hpp"

#include <span>
#include <string_view>

namespace prvsly::nextstep {

/** @brief One of the admin's pictures, by the kit's name for it, as a page
 *         names it in `var(--name)`. */
struct NamedPicture {
  std::string_view name{};                ///< The kit's name, as `--Workspace`'s `Workspace`; empty by default.
  const kit::Picture *picture = nullptr;  ///< The picture; none by default.
};

/**
 * @brief A picture by the kit's name for it.
 * @param pictures The pictures to look in.
 * @param name The name, any.
 * @return The first of @p pictures of that name; `nullptr` where none is.
 */
[[nodiscard]] const kit::Picture *PictureNamed(std::span<const NamedPicture> pictures, std::string_view name);

/** @brief Which drawing of a board. */
enum class BoardSize {
  Own,   ///< At its own `72` by `48`, as the Info panel shows it.
  Boot,  ///< At twice that, `144` by `96`, as the boot screen shows it.
};

/**
 * @brief The drawing of a board.
 * @param board The board (`prvsly_which_board()`).
 * @param size Which drawing; its own size, `BoardSize::Own`, by default.
 * @return Its drawing; the Pi 5's for any other board, as the web UI shows
 *         the Pi 5 for a board it has no drawing of (`ANY_BOARD` in
 *         `admin/interface/app/words.js`).
 */
[[nodiscard]] const kit::Picture &BoardPicture(prvsly_board board, BoardSize size = BoardSize::Own);

/**
 * @brief Draws one of the admin's pictures.
 * @param canvas Where; what falls outside it is left out.
 * @param top_left Where the picture's top left pixel goes, any.
 * @param picture The picture. One whose pixels aren't `width` times
 *        `height`, or with a side below `1`, draws nothing.
 * @param opacity How much of the picture shows, as CSS's `opacity` lays it:
 *        `kFullCoverage`, the default, all of it; `0` nothing; and each value
 *        between that share of each pixel's own opacity, as the boot screen
 *        brings its board and wordmark in.
 */
void DrawPicture(Canvas &canvas, Point top_left, const kit::Picture &picture, std::uint8_t opacity = kFullCoverage);

/**
 * @brief Draws part of one of the admin's pictures stretched or squeezed
 *        into a box, each pixel taking the part's pixel under its middle, as
 *        `image-rendering: pixelated` does. The boot screen squeezes its
 *        board's streaks so.
 * @param canvas Where; what falls outside it is left out.
 * @param box The box, any.
 * @param picture The picture. One whose pixels aren't `width` times
 *        `height`, or with a side below `1`, draws nothing, as does a box
 *        with a side below `1`.
 * @param part The part of the picture, in its columns and rows. One with a
 *        side below `1` or reaching outside the picture draws nothing.
 * @param opacity How much of it shows, as for `DrawPicture()`;
 *        `kFullCoverage`, all, by default.
 */
void DrawPart(Canvas &canvas, const Rect &box, const kit::Picture &picture, const Rect &part,
              std::uint8_t opacity = kFullCoverage);

/**
 * @brief Draws one of the admin's pictures into a box, as the kit draws
 *        `.art` with `background-size: contain`: as large as fits the box
 *        with its shape kept, centered, its edges put on the nearest whole
 *        pixels, and each pixel taking the picture's pixel under its middle,
 *        as `image-rendering: pixelated` does. WebKit draws Previously's
 *        157 by 192 picture into a 48 by 48 box so, to the pixel.
 * @param canvas Where; what falls outside it is left out.
 * @param box The box, any.
 * @param picture The picture. One whose pixels aren't `width` times
 *        `height`, or with a side below `1`, draws nothing, as does a box
 *        with a side below `1`.
 */
void DrawArt(Canvas &canvas, const Rect &box, const kit::Picture &picture);

}  // namespace prvsly::nextstep

#endif  // PRVSLY_INTERFACE_NEXTSTEP_PICTURES_HPP_
