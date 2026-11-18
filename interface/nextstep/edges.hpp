/**
 * @file edges.hpp
 * @brief The four edges every surface of the kit is drawn with.
 *
 * NeXTSTEP lit its surfaces from the top left, and each edge is two lines
 * of its grays round a box, apart from a slider's slot, which is one. The
 * admin lays a picture of each round a box
 * (`design/edges.py` and `design/kit/base.css`); this lays the same
 * pattern, pixel for pixel, out of the same pictures
 * (`prvsly_kit_edges.hpp`, `scripts/build/kit_edges.py`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_NEXTSTEP_EDGES_HPP_
#define PRVSLY_INTERFACE_NEXTSTEP_EDGES_HPP_

#include "interface/nextstep/canvas.hpp"

#include "prvsly_kit_edges.hpp"

namespace prvsly::nextstep {

/** @brief An edge of the kit. */
enum class Edge {
  /// A surface lower than what is round it, a field or a well: dark gray
  /// outside and black inside on the top and left, white on the bottom and
  /// right (`kit::kEdgeSunken`).
  Sunken,
  /// A surface higher than what is round it, a button or a tile: white on
  /// the top and left, black outside and dark gray inside on the bottom and
  /// right (`kit::kEdgeRaised`).
  Raised,
  /// A notch round a titled group: dark gray then white on the top and
  /// left, white then dark gray on the bottom and right (`kit::kEdgeGroove`).
  Groove,
  /// The slot a slider's knob runs in: one line, black on the top and left
  /// and at the top right and bottom left corners, white on the bottom and
  /// right; inside it the box keeps its own pixels (`kit::kEdgeSlot`).
  Slot,
};

/// The lines on each side of an edge: `2`, the pattern's rows and columns
/// before and after its middle one.
inline constexpr int kEdgeLines = 2;

static_assert(kit::kEdgePatternSize == kEdgeLines + 1 + kEdgeLines,
              "an edge pattern is two lines on each side of one middle row and column");

/// The smallest box an edge is drawn round: `4` by `4`, its lines on each
/// side. A smaller box gets no edge.
inline constexpr int kEdgeBoxMin = kEdgeLines + kEdgeLines;

/**
 * @brief Draws an edge round a box, as the admin's kit lays its picture
 *        round one.
 *
 * The pattern's two outer rows and columns become the box's two outermost
 * on each side, corners included, and its middle row and column repeat
 * along each side. Where the pattern is clear, and inside the lines, the
 * box keeps its own pixels.
 *
 * @param canvas Where; what falls outside it is left out.
 * @param box The box, its edge on its outermost pixels; narrower or lower
 *        than `kEdgeBoxMin` gets none.
 * @param edge Which edge.
 */
void DrawEdge(Canvas &canvas, const Rect &box, Edge edge);

}  // namespace prvsly::nextstep

#endif  // PRVSLY_INTERFACE_NEXTSTEP_EDGES_HPP_
