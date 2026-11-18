/**
 * @file edges.cpp
 * @brief The four edges of the kit: see `edges.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/nextstep/edges.hpp"

#include "core/memory/span_at.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly::nextstep {

namespace {

/// The pattern's middle row and column, which repeat along a box's sides:
/// `2`, right after the lines.
constexpr std::size_t kMiddle = kEdgeLines;

/**
 * @brief An edge's pattern.
 * @param edge The edge.
 * @return Its pattern out of `prvsly_kit_edges.hpp`.
 */
const kit::EdgePattern &PatternOf(Edge edge) {
  switch (edge) {
    case Edge::Sunken:
      return kit::kEdgeSunken;
    case Edge::Raised:
      return kit::kEdgeRaised;
    case Edge::Slot:
      return kit::kEdgeSlot;
    case Edge::Groove:
      break;
  }
  return kit::kEdgeGroove;
}

/**
 * @brief The pattern's row or column a box's row or column takes.
 * @param offset The box's row or column, from `0` to @p length less one.
 * @param length The box's rows or columns, `kEdgeBoxMin` or more.
 * @return The two lines' own for the first and last two, the middle's for
 *         every other.
 */
std::size_t PatternIndex(int offset, int length) {
  if (offset < kEdgeLines) {
    return static_cast<std::size_t>(offset);
  }
  if (offset >= length - kEdgeLines) {
    return kit::kEdgePatternSize - static_cast<std::size_t>(length - offset);
  }
  return kMiddle;
}

/**
 * @brief Draws one of a box's pixels from the pattern, unless it is clear
 *        there.
 * @param canvas Where.
 * @param box The box.
 * @param pattern The edge's pattern.
 * @param at The pixel, in the box's own rows and columns.
 */
void DrawPixel(Canvas &canvas, const Rect &box, const kit::EdgePattern &pattern, Point at) {
  const std::span<const std::array<std::uint32_t, kit::kEdgePatternSize>> rows{pattern};
  const std::uint32_t pixel = At(std::span{At(rows, PatternIndex(at.row, box.height))}, PatternIndex(at.column, box.width));
  if (pixel != kit::kEdgeClear) {
    canvas.Set({.column = box.left + at.column, .row = box.top + at.row}, Color565(pixel));
  }
}

}  // namespace

void DrawEdge(Canvas &canvas, const Rect &box, Edge edge) {
  if (box.width < kEdgeBoxMin || box.height < kEdgeBoxMin) {
    return;
  }
  const kit::EdgePattern &pattern = PatternOf(edge);
  for (int row = 0; row < box.height; ++row) {
    const bool across = row < kEdgeLines || row >= box.height - kEdgeLines;
    for (int column = 0; column < box.width; ++column) {
      const bool beside = column < kEdgeLines || column >= box.width - kEdgeLines;
      // Inside the lines the box keeps its own pixels.
      if (across || beside) {
        DrawPixel(canvas, box, pattern, {.column = column, .row = row});
      }
    }
  }
}

}  // namespace prvsly::nextstep
