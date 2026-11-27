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

/** @brief Where in a part the search for it starts (`AnchorOf()`). */
struct PartAnchor {
  /// The part's row looked for first, from `0`; `0` by default.
  int row = 0;
  /// The column in that row the comparison starts at, from `0`; `0` by
  /// default.
  int column = 0;
};

/**
 * @brief Where the search for a part starts: its row whose pixels change most
 *        often from one column to the next, the first such row on a tie, and
 *        in it the column where its first change begins.
 *
 * The row and the column after the anchor's differ there, so a flat area of
 * the picture, one color however wide, fails a place after at most two
 * comparisons. A part's flat rows, such as the light gray above and below a
 * panel's title, would otherwise match far along every place of a flat area
 * of that color.
 *
 * @param part The part.
 * @return The row and column; row `0` and column `0` for a part of one color
 *         and for an empty part, and column `0` in a row without a change.
 */
[[nodiscard]] PartAnchor AnchorOf(const Rgb565Area &part);

/**
 * @brief Whether a picture shows a part, pixel for pixel, anywhere in it.
 *
 * It looks along each row for the part's anchor row from the anchor's
 * column on (`AnchorOf()`) and, where that matches, compares the whole part,
 * so a picture without the part costs about one comparison a pixel, also
 * where it has large areas of one color.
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
