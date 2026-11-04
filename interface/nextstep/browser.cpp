/**
 * @file browser.cpp
 * @brief A browser of the kit: see `browser.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/nextstep/browser.hpp"

#include "core/memory/span_at.hpp"
#include "interface/nextstep/edges.hpp"
#include "interface/nextstep/list.hpp"
#include "interface/nextstep/pictures.hpp"
#include "interface/nextstep/scrolled_list.hpp"
#include "interface/nextstep/scroller.hpp"
#include "interface/nextstep/text.hpp"

#include "prvsly_kit_pictures.hpp"
#include "prvsly_kit_tokens.hpp"

namespace prvsly::nextstep {

namespace {

/// What lies round a sunken box's inside along its top and left: the edge's
/// outer line and its inner one.
constexpr int kSunkenInset = kSides * kit::kEdgeBorder;
/// The strip along the foot: its face, the bar's light line on either side,
/// and the sunken edge's outer line all round and its inner line along the
/// top: `21` px, as `.browser > .bar.across` is.
constexpr int kStripHeight = kit::kScrollerFace + (kSides * kit::kScrollerLine) + kSunkenInset + kit::kEdgeBorder;
/// A column's title's words: white and bold, as `.browser .heading` sets them.
constexpr TextStyle kTitleStyle{.weight = Weight::Bold, .color = kit::kWhite};

/**
 * @brief How wide a column is.
 * @param box The browser.
 * @return Half of what the gap between the two columns in view leaves, in
 *         whole pixels.
 */
int ColumnWidth(const Rect &box) { return (box.width - kit::kBrowserGap) / static_cast<int>(kBrowserColumnsInView); }

/**
 * @brief Draws a column's title: the dark gray in its sunken edge, which
 *        leaves the panel's light gray as the edge's inner line along its
 *        foot and right, and its folder's name centered in white bold.
 * @param canvas Where.
 * @param title The title, its edge included.
 * @param words The folder's name.
 */
void DrawTitle(Canvas &canvas, const Rect &title, std::string_view words) {
  canvas.Fill({.left = title.left + kSunkenInset,
               .top = title.top + kSunkenInset,
               .width = title.width - (kSides * kSunkenInset),
               .height = title.height - (kSides * kSunkenInset)},
              Color565(kit::kDark));
  DrawEdge(canvas, title, Edge::Sunken);
  const float width = TextWidth(words, kTitleStyle);
  DrawText(canvas,
           {.column = static_cast<float>(title.left) + ((static_cast<float>(title.width) - width) / static_cast<float>(kSides)),
            .row = BaselineRow({.top = static_cast<float>(title.top + kSunkenInset), .height = kit::kLine}, kTitleStyle)},
           words, kTitleStyle);
}

/**
 * @brief Draws one column: its title, and its list in a scroller, an arrow
 *        on each folder at the row's right, standing in the row's middle.
 * @param canvas Where.
 * @param boxes Where the column stands.
 * @param column The column.
 */
void DrawColumn(Canvas &canvas, const BrowserColumnBoxes &boxes, const BrowserColumn &column) {
  DrawTitle(canvas, boxes.title, column.title);
  const Rect view = DrawScrolledList(
      canvas, boxes.list, {.rows = column.rows, .chosen = column.chosen, .scrolled = column.scrolled, .focused = column.focused});
  Canvas inside = canvas.Clipped(view);
  for (std::size_t index = 0; index < column.rows.size() && index < column.folders.size(); ++index) {
    if (!At(column.folders, index)) {
      continue;
    }
    const Rect row = ListRow(view, index, column.scrolled);
    DrawPicture(inside,
                {.column = row.left + row.width - kit::kListInset - kit::kBranchGap - kit::kBranchSize,
                 .row = row.top + ((row.height - kit::kBranchSize) / kSides)},
                column.chosen == index ? kit::kBranchChosen : kit::kBranch);
  }
}

/**
 * @brief The face of the bar inside the strip along the browser's foot.
 * @param box The browser.
 * @return The face, inside the bar's light line.
 */
Rect StripFaceOf(const Rect &box) {
  const Rect strip = BrowserStrip(box);
  const int before = kSunkenInset + kit::kScrollerLine;
  const int after = kit::kEdgeBorder + kit::kScrollerLine;
  return {.left = strip.left + before, .top = strip.top + before, .width = strip.width - before - after, .height = strip.height - before - after};
}

/**
 * @brief What the strip's bar shows: the path's columns, the two in view.
 * @param box The browser.
 * @param view Its columns and which of them are in view.
 * @return The bar's content, how much shows and how far it is scrolled.
 */
BarFace StripBarOf(const Rect &box, const BrowserView &view) {
  const int width = ColumnWidth(box);
  const auto columns = static_cast<int>(view.columns.size());
  const int content = columns > 0 ? (columns * width) + ((columns - 1) * kit::kBrowserGap) : 0;
  return {.way = BarWay::Across,
          .content = content,
          .showing = box.width,
          .scrolled = static_cast<int>(view.first) * (width + kit::kBrowserGap)};
}

}  // namespace

BrowserColumnBoxes BrowserColumnAt(const Rect &box, std::size_t place) {
  const int width = ColumnWidth(box);
  const int left = box.left + (static_cast<int>(place) * (width + kit::kBrowserGap));
  const int list_top = box.top + kit::kBrowserTitle + kit::kBrowserTitleGap;
  const int columns_foot = box.top + box.height - kStripHeight - kit::kBrowserTitleGap;
  return {.title = {.left = left, .top = box.top, .width = width, .height = kit::kBrowserTitle},
          .list = {.left = left, .top = list_top, .width = width, .height = columns_foot - list_top}};
}

Rect BrowserStrip(const Rect &box) {
  return {.left = box.left, .top = box.top + box.height - kStripHeight, .width = box.width, .height = kStripHeight};
}

void DrawBrowser(Canvas &canvas, const Rect &box, const BrowserView &view) {
  for (std::size_t place = 0; place < kBrowserColumnsInView && view.first + place < view.columns.size(); ++place) {
    DrawColumn(canvas, BrowserColumnAt(box, place), At(view.columns, view.first + place));
  }
  // The strip: the light gray inside its sunken edge, and the bar's face
  // inside the bar's light line, along the path.
  const Rect strip = BrowserStrip(box);
  canvas.Fill({.left = strip.left + kit::kEdgeBorder,
               .top = strip.top + kit::kEdgeBorder,
               .width = strip.width - (kSides * kit::kEdgeBorder),
               .height = strip.height - (kSides * kit::kEdgeBorder)},
              Color565(kit::kLight));
  DrawEdge(canvas, strip, Edge::Sunken);
  DrawBarFace(canvas, StripFaceOf(box), StripBarOf(box, view));
}

std::optional<std::size_t> BrowserRowAt(const Rect &box, std::size_t place, const BrowserColumn &column, Point pixel) {
  return ScrolledListRowAt(BrowserColumnAt(box, place).list, {.count = column.rows.size(), .scrolled = column.scrolled}, pixel);
}

BarArrow BrowserColumnArrowAt(const Rect &box, std::size_t place, const BrowserColumn &column, Point pixel) {
  return ScrolledListArrowAt(BrowserColumnAt(box, place).list, {.count = column.rows.size(), .scrolled = column.scrolled}, pixel);
}

BarArrow BrowserStripArrowAt(const Rect &box, const BrowserView &view, Point pixel) {
  return BarArrowAt(StripFaceOf(box), StripBarOf(box, view), pixel);
}

int BrowserRowsInView(const Rect &box) { return ScrolledListRowsInView(BrowserColumnAt(box, 0).list); }

}  // namespace prvsly::nextstep
