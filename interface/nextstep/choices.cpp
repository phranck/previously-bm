/**
 * @file choices.cpp
 * @brief A row of the kit's choice cells: see `choices.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/nextstep/choices.hpp"

#include "core/memory/span_at.hpp"
#include "interface/nextstep/edges.hpp"
#include "interface/nextstep/frame.hpp"
#include "interface/nextstep/text.hpp"

#include "prvsly_kit_tokens.hpp"

#include <algorithm>
#include <cmath>

namespace prvsly::nextstep {

namespace {

/// From a cell's outer edge to its words above and below: the edge's border
/// and the padding.
constexpr int kInsetBlock = kit::kEdgeBorder + kit::kChoicePadBlock;
/// From a cell's outer edge to its words either side, likewise.
constexpr int kInsetInline = kit::kEdgeBorder + kit::kChoicePadInline;

/**
 * @brief How wide a cell is laid out, before it is put on pixels.
 * @param cell The cell.
 * @return Its width to a fraction, its edge included, never below
 *         `kit::kChoiceMin`.
 */
float LaidOutWidth(const Choice &cell) {
  return std::max(static_cast<float>(kit::kChoiceMin), TextWidth(cell.label, TextStyle{}) + static_cast<float>(kSides * kInsetInline));
}

}  // namespace

int ChoicesHeight() { return kit::kLine + (kSides * kInsetBlock); }

int ChoicesWidth(std::span<const Choice> cells) {
  float width = 0.0F;
  for (const Choice &cell : cells) {
    width += LaidOutWidth(cell);
  }
  return static_cast<int>(std::lround(width));
}

void DrawChoices(Canvas &canvas, Point top_left, std::span<const Choice> cells, std::optional<std::size_t> focused) {
  const TextStyle style{};
  const int baseline =
      BaselineRow({.top = static_cast<float>(top_left.row + kInsetBlock), .height = kit::kLine}, style);
  float left = static_cast<float>(top_left.column);
  for (std::size_t index = 0; index < cells.size(); ++index) {
    const Choice &cell = At(cells, index);
    const float width = LaidOutWidth(cell);
    const auto first = static_cast<int>(std::lround(left));
    const auto last = static_cast<int>(std::lround(left + width));
    const Rect box{.left = first, .top = top_left.row, .width = last - first, .height = ChoicesHeight()};
    canvas.Fill(box, Color565(cell.chosen ? kit::kWhite : kit::kLight));
    DrawEdge(canvas, box, Edge::Raised);
    // The words are centered in the room inside the padding, to a fraction.
    const float room = width - static_cast<float>(kSides * kInsetInline);
    const float column = left + static_cast<float>(kInsetInline) + ((room - TextWidth(cell.label, style)) / static_cast<float>(kSides));
    DrawText(canvas, {.column = column, .row = baseline}, cell.label, style);
    if (focused == index) {
      DrawFocusRing(canvas, box);
    }
    left += width;
  }
}

}  // namespace prvsly::nextstep
