/**
 * @file group.cpp
 * @brief A titled group of the kit: see `group.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/nextstep/group.hpp"

#include "interface/nextstep/edges.hpp"
#include "interface/nextstep/text.hpp"

#include "prvsly_kit_tokens.hpp"

#include <cmath>

namespace prvsly::nextstep {

namespace {

/// Where the groove begins below the group's top: half the name's line.
constexpr int kGrooveTop = kit::kLine / kSides;

}  // namespace

Rect GroupContent(const Rect &box) {
  const int top = kGrooveTop + kit::kGroupAir;
  return {.left = box.left + kit::kGroupPad,
          .top = box.top + top,
          .width = box.width - (kSides * kit::kGroupPad),
          .height = box.height - top - kit::kGroupPad};
}

void DrawGroup(Canvas &canvas, const Rect &box, std::string_view title) {
  DrawEdge(canvas, {.left = box.left, .top = box.top + kGrooveTop, .width = box.width, .height = box.height - kGrooveTop},
           Edge::Groove);
  const TextStyle style{};
  // The name's box is centered to a fraction and put on pixels edge by edge,
  // as a browser draws it; its gray hides the groove behind it.
  const float width = TextWidth(title, style) + static_cast<float>(kSides * kit::kGroupTitleGap);
  const float left = static_cast<float>(box.left) + ((static_cast<float>(box.width) - width) / static_cast<float>(kSides));
  const auto first = static_cast<int>(std::lround(left));
  const auto last = static_cast<int>(std::lround(left + width));
  canvas.Fill({.left = first, .top = box.top, .width = last - first, .height = kit::kLine}, Color565(kit::kLight));
  DrawText(canvas,
           {.column = left + static_cast<float>(kit::kGroupTitleGap),
            .row = BaselineRow({.top = static_cast<float>(box.top), .height = kit::kLine}, style)},
           title, style);
}

}  // namespace prvsly::nextstep
