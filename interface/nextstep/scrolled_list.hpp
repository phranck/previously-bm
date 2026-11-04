/**
 * @file scrolled_list.hpp
 * @brief A selection list in a scroller of the kit: a browser's column, the
 *        list of drives, the list of sizes New Blank Disk... offers.
 *
 * As the admin draws `nx-scroller` round `.options` (`design/kit/scroller.css`
 * and `design/kit/list.css`): the scroller's edge and bar, sized by how many
 * rows there are, and the list (`list.hpp`) in its view. What a click on such
 * a list lands on is found here as well, so every list is drawn and clicked
 * through the same functions.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_NEXTSTEP_SCROLLED_LIST_HPP_
#define PRVSLY_INTERFACE_NEXTSTEP_SCROLLED_LIST_HPP_

#include "interface/nextstep/canvas.hpp"
#include "interface/nextstep/list.hpp"
#include "interface/nextstep/scroller.hpp"

#include <cstddef>
#include <optional>

namespace prvsly::nextstep {

/** @brief How many rows a scrolled list has and how far they are scrolled. */
struct ScrolledRows {
  std::size_t count = 0;  ///< How many rows the list has; none by default.
  int scrolled = 0;       ///< How far they are scrolled up, in pixels, from `0`; not scrolled by default.
};

/**
 * @brief Draws a scroller and the selection list in its view.
 * @param canvas Where; what falls outside it is left out.
 * @param box The scroller, its edge on its outermost pixels.
 * @param list The list: its rows set how long the content is, and `scrolled`
 *        how far it is scrolled.
 * @return The scroller's view, where the list was drawn, for what is drawn on
 *         its rows after.
 */
Rect DrawScrolledList(Canvas &canvas, const Rect &box, const ListView &list);

/**
 * @brief The row of a scrolled list a pixel lies in.
 * @param box The scroller, as `DrawScrolledList()` takes it.
 * @param rows How many rows the list has and how far they are scrolled.
 * @param pixel The pixel.
 * @return The row's index; none for a pixel outside the view, on the bar, or
 *         below the last row.
 */
[[nodiscard]] std::optional<std::size_t> ScrolledListRowAt(const Rect &box, const ScrolledRows &rows, Point pixel);

/**
 * @brief Which arrow of a scrolled list's scroller a pixel lies in.
 * @param box The scroller.
 * @param rows How many rows the list has and how far they are scrolled.
 * @param pixel The pixel.
 * @return The arrow; none for a pixel in no arrow button, and while the rows
 *         fit the view.
 */
[[nodiscard]] BarArrow ScrolledListArrowAt(const Rect &box, const ScrolledRows &rows, Point pixel);

/**
 * @brief How many rows a scrolled list shows at once.
 * @param box The scroller.
 * @return The whole rows that fit in its view.
 */
[[nodiscard]] int ScrolledListRowsInView(const Rect &box);

}  // namespace prvsly::nextstep

#endif  // PRVSLY_INTERFACE_NEXTSTEP_SCROLLED_LIST_HPP_
