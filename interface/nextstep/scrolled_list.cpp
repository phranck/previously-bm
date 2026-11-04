/**
 * @file scrolled_list.cpp
 * @brief A selection list in a scroller of the kit: see `scrolled_list.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/nextstep/scrolled_list.hpp"

#include "prvsly_kit_tokens.hpp"

namespace prvsly::nextstep {

namespace {

/**
 * @brief What a list of rows holds, for its scroller.
 * @param rows How many rows and how far they are scrolled.
 * @return The content `rows.count` rows of `kit::kListRow` make, scrolled.
 */
ScrollerView ContentOf(const ScrolledRows &rows) {
  return {.content = static_cast<int>(rows.count) * kit::kListRow, .scrolled = rows.scrolled};
}

}  // namespace

Rect DrawScrolledList(Canvas &canvas, const Rect &box, const ListView &list) {
  DrawScroller(canvas, box, ContentOf({.count = list.rows.size(), .scrolled = list.scrolled}));
  const Rect view = ScrollerContent(box);
  DrawList(canvas, view, list);
  return view;
}

std::optional<std::size_t> ScrolledListRowAt(const Rect &box, const ScrolledRows &rows, Point pixel) {
  const Rect view = ScrollerContent(box);
  if (pixel.column < view.left || pixel.column >= view.left + view.width || pixel.row < view.top || pixel.row >= view.top + view.height) {
    return std::nullopt;
  }
  const auto row = static_cast<std::size_t>((pixel.row - view.top + rows.scrolled) / kit::kListRow);
  return row < rows.count ? std::optional<std::size_t>{row} : std::nullopt;
}

BarArrow ScrolledListArrowAt(const Rect &box, const ScrolledRows &rows, Point pixel) {
  return ScrollerArrowAt(box, ContentOf(rows), pixel);
}

int ScrolledListRowsInView(const Rect &box) { return ScrollerContent(box).height / kit::kListRow; }

}  // namespace prvsly::nextstep
