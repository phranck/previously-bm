/**
 * @file list.hpp
 * @brief A selection list of the kit: rows of words on the light gray, the
 *        chosen one white.
 *
 * As the admin draws `.options` and `.option` (`design/kit/list.css`), which
 * is how NeXTSTEP 3.3 draws a selection list and a browser's column: each row
 * `kit::kListRow` tall, its words `kit::kListInset` in and lifted by
 * `kit::kCapLift`, black on the light gray and on the chosen row's white, and
 * the keyboard's ring round the list while it has the focus.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_NEXTSTEP_LIST_HPP_
#define PRVSLY_INTERFACE_NEXTSTEP_LIST_HPP_

#include "interface/nextstep/canvas.hpp"
#include "interface/nextstep/text.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::nextstep {

/** @brief A selection list as it stands. */
struct ListView {
  /// Its rows' words, UTF-8, from the top; none by default.
  std::span<const std::string_view> rows{};
  /// The chosen row's index; none, the default, for a list with nothing
  /// chosen. One past the last row is none either.
  std::optional<std::size_t> chosen{};
  /// How far the rows are scrolled up, in pixels, from `0`, the default, for
  /// the first row at the top.
  int scrolled = 0;
  /// Whether the keyboard is at it, which draws the ring round it; `false`
  /// by default.
  bool focused = false;
};

/**
 * @brief Where a row of a selection list stands.
 * @param box The list's view.
 * @param index The row, from `0`.
 * @param scrolled How far the rows are scrolled up, in pixels, from `0`.
 * @return The row: as wide as the view, `kit::kListRow` tall, the first at
 *         the view's top less `scrolled`.
 */
[[nodiscard]] Rect ListRow(const Rect &box, std::size_t index, int scrolled);

/**
 * @brief The line a row's words stand on, as `.option` sets it: the kit's
 *        line centered over the room the row keeps under its words, twice
 *        `kit::kCapLift`, so the words stand that much higher.
 * @param row The row, as `ListRow()` gives it.
 * @return The line, for `BaselineRow()` with the words' style; what else a
 *         row says, such as the disk in a drive, stands on it too.
 */
[[nodiscard]] TextLine ListRowLine(const Rect &row);

/**
 * @brief Draws a selection list.
 * @param canvas Where; what falls outside it is left out.
 * @param box The list's view: its light gray, and the rows cut at its edges.
 * @param list The list.
 */
void DrawList(Canvas &canvas, const Rect &box, const ListView &list);

}  // namespace prvsly::nextstep

#endif  // PRVSLY_INTERFACE_NEXTSTEP_LIST_HPP_
