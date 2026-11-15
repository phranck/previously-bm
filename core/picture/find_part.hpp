/**
 * @file find_part.hpp
 * @brief Whether a picture shows a part, such as a panel's title, wherever
 *        it stands.
 *
 * The emulator looks for NeXTSTEP's Power panel and for its Workspace menu
 * on the NeXT's screen so (`emulator/previous/machine/shown_screen.hpp`), by
 * the pixels that `tests/pi/screens.json` names, as `tests/pi/screens.py`
 * finds them in a screenshot.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PICTURE_FIND_PART_HPP_
#define PRVSLY_CORE_PICTURE_FIND_PART_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly {

/** @brief RGB565 pixels as `core/picture/rgb565.h` lays them out, row by row
 *         from the top left, the rows `pitch` pixels apart. */
struct Rgb565Area {
  /// The pixels, at least `pitch` times `height` less the last row's spare
  /// ones; empty, no picture, by default.
  std::span<const std::uint16_t> pixels{};
  /// The pixels from one row to the next, at least `width`; `0` by default.
  std::size_t pitch = 0;
  int width = 0;   ///< The columns; `0`, none, by default.
  int height = 0;  ///< The rows; `0`, none, by default.
};

/**
 * @brief Whether a picture shows a part, pixel for pixel, anywhere in it.
 *
 * It looks along each row for the part's first row and, where that matches,
 * compares the rest, so a picture without the part costs about one
 * comparison a pixel.
 *
 * @param picture The picture.
 * @param part The part.
 * @return `true` where every pixel of @p part stands in @p picture with the
 *         part whole inside its `width` and `height`; `false` otherwise, for
 *         an empty picture or part, and for an area whose pixels are fewer
 *         than its rows need.
 */
[[nodiscard]] bool ContainsPart(const Rgb565Area &picture, const Rgb565Area &part);

}  // namespace prvsly

#endif  // PRVSLY_CORE_PICTURE_FIND_PART_HPP_
