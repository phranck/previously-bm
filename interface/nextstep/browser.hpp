/**
 * @file browser.hpp
 * @brief A browser of the kit: two titled columns of a path in view, an
 *        arrow on each folder, and the scroller along the foot that moves
 *        along the path.
 *
 * As the admin draws `nx-scroller.browser` (`design/kit/browser.css`),
 * measured off NeXTSTEP 3.3's Open panel: the columns `kit::kBrowserGap`
 * apart, each a sunken dark gray title `kit::kBrowserTitle` tall with its
 * folder's name in white bold, `kit::kBrowserTitleGap` above a selection list
 * in a scroller (`list.hpp`, `scroller.hpp`), whose folders carry the kit's
 * arrow; under them, `kit::kBrowserTitleGap` lower, a sunken strip holding a
 * scroller's face along the path.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_NEXTSTEP_BROWSER_HPP_
#define PRVSLY_INTERFACE_NEXTSTEP_BROWSER_HPP_

#include "interface/nextstep/canvas.hpp"
#include "interface/nextstep/scroller.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::nextstep {

/// The columns a browser shows at once: `2`, as the Open panel does.
inline constexpr std::size_t kBrowserColumnsInView = 2;

/** @brief One column of a browser: a folder and what it holds. */
struct BrowserColumn {
  std::string_view title{};  ///< The folder's name, UTF-8; empty by default.
  /// Its rows' words, UTF-8, from the top; none by default.
  std::span<const std::string_view> rows{};
  /// Which of them are folders, which carry the arrow, by row; as many as
  /// `rows` or fewer, a row past them a file. None by default.
  std::span<const bool> folders{};
  /// The chosen row's index; none, the default, for a column with nothing
  /// chosen.
  std::optional<std::size_t> chosen{};
  /// How far its rows are scrolled up, in pixels, from `0`, the default.
  int scrolled = 0;
  /// Whether the keyboard is at it, which draws the ring round its list;
  /// `false` by default.
  bool focused = false;
};

/** @brief A browser as it stands. */
struct BrowserView {
  /// Every column of the path, from the root's; none by default.
  std::span<const BrowserColumn> columns{};
  /// The first column in view, from `0`, the default; the one after it is
  /// the other.
  std::size_t first = 0;
};

/** @brief Where a column in view stands. */
struct BrowserColumnBoxes {
  Rect title{};  ///< Its title, the sunken edge included; nothing by default.
  Rect list{};   ///< Its list's scroller, as `DrawScroller()` takes it; nothing by default.
};

/**
 * @brief Where a column in view stands.
 * @param box The browser, its strip along the foot included.
 * @param place The column's place in view: `0` for the left one, `1` for the
 *        right.
 * @return Its title and its list's scroller: each column half of what the
 *         gap between them leaves, in whole pixels.
 */
[[nodiscard]] BrowserColumnBoxes BrowserColumnAt(const Rect &box, std::size_t place);

/**
 * @brief Where the strip along a browser's foot stands.
 * @param box The browser.
 * @return The strip, its sunken edge included.
 */
[[nodiscard]] Rect BrowserStrip(const Rect &box);

/**
 * @brief The row of a column's list a pixel lies in.
 * @param box The browser.
 * @param place The column's place in view: `0` or `1`.
 * @param column The column, whose rows and scrolling decide it.
 * @param pixel The pixel.
 * @return The row's index; none for a pixel outside the list's view, on its
 *         bar, or below the last row.
 */
[[nodiscard]] std::optional<std::size_t> BrowserRowAt(const Rect &box, std::size_t place, const BrowserColumn &column, Point pixel);

/**
 * @brief Which arrow of a column's scroller a pixel lies in.
 * @param box The browser.
 * @param place The column's place in view: `0` or `1`.
 * @param column The column.
 * @param pixel The pixel.
 * @return The arrow; none for a pixel in no arrow button.
 */
[[nodiscard]] BarArrow BrowserColumnArrowAt(const Rect &box, std::size_t place, const BrowserColumn &column, Point pixel);

/**
 * @brief Which arrow of the strip along a browser's foot a pixel lies in.
 * @param box The browser.
 * @param view Its columns and which of them are in view.
 * @param pixel The pixel.
 * @return The arrow, left or right; none for a pixel in no arrow button and
 *         while the path has no more columns than show.
 */
[[nodiscard]] BarArrow BrowserStripArrowAt(const Rect &box, const BrowserView &view, Point pixel);

/**
 * @brief How many rows a column's list shows at once.
 * @param box The browser.
 * @return The whole rows that fit in the list's view.
 */
[[nodiscard]] int BrowserRowsInView(const Rect &box);

/**
 * @brief Draws a browser: the two columns in view, and the strip along its
 *        foot, a knob in it and its arrows while the path has more columns
 *        than show.
 * @param canvas Where; what falls outside it is left out.
 * @param box The browser.
 * @param view Its columns and which of them are in view.
 */
void DrawBrowser(Canvas &canvas, const Rect &box, const BrowserView &view);

}  // namespace prvsly::nextstep

#endif  // PRVSLY_INTERFACE_NEXTSTEP_BROWSER_HPP_
