/**
 * @file trough.cpp
 * @brief The trough and the knob's dimple: see `trough.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/nextstep/trough.hpp"

#include "interface/nextstep/edges.hpp"
#include "interface/nextstep/pictures.hpp"

#include "prvsly_kit_pictures.hpp"
#include "prvsly_kit_tokens.hpp"

#include <cmath>
#include <cstdint>

namespace prvsly::nextstep {

void FillTrough(Canvas &canvas, const Rect &area, Point origin) {
  const std::uint16_t first = Color565(kit::kTrough.first);
  const std::uint16_t second = Color565(kit::kTrough.second);
  const int half = kit::kTrough.tile / kSides;
  for (int row = area.top; row < area.top + area.height; ++row) {
    for (int column = area.left; column < area.left + area.width; ++column) {
      // Which quarter of its tile the pixel is in: the top right and the
      // bottom left take the first color.
      const bool right = ((((column - origin.column) % kit::kTrough.tile) + kit::kTrough.tile) % kit::kTrough.tile) >= half;
      const bool lower = ((((row - origin.row) % kit::kTrough.tile) + kit::kTrough.tile) % kit::kTrough.tile) >= half;
      canvas.Set({.column = column, .row = row}, right != lower ? first : second);
    }
  }
}

void DrawKnob(Canvas &canvas, const KnobLayout &knob, bool dimple) {
  const auto left = static_cast<int>(std::lround(knob.left));
  const auto top = static_cast<int>(std::lround(knob.top));
  const Rect box{.left = left,
                 .top = top,
                 .width = static_cast<int>(std::lround(knob.left + knob.width)) - left,
                 .height = static_cast<int>(std::lround(knob.top + knob.height)) - top};
  canvas.Fill(box, Color565(kit::kLight));
  DrawEdge(canvas, box, Edge::Raised);
  if (!dimple) {
    return;
  }
  // The middle of the knob inside its border, as laid out.
  const auto middle = [](float start, float length) {
    return start + static_cast<float>(kit::kEdgeBorder) +
           ((length - static_cast<float>(kSides * kit::kEdgeBorder)) / static_cast<float>(kSides));
  };
  const float offset = static_cast<float>(kit::kDimpleSize) / static_cast<float>(kSides);
  DrawPicture(canvas,
              {.column = static_cast<int>(std::lround(middle(knob.left, knob.width) - offset)),
               .row = static_cast<int>(std::lround(middle(knob.top, knob.height) - offset))},
              kit::kDimple);
}

}  // namespace prvsly::nextstep
