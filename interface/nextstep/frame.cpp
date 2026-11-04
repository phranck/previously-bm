/**
 * @file frame.cpp
 * @brief The kit's frame line and focus ring: see `frame.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/nextstep/frame.hpp"

#include "prvsly_kit_tokens.hpp"

#include <cstdint>

namespace prvsly::nextstep {

namespace {

/**
 * @brief Draws a black line of a width on a rectangle's outermost pixels.
 * @param canvas Where.
 * @param box The rectangle.
 * @param width The line's width, from `1` up.
 */
void DrawOutline(Canvas &canvas, const Rect &box, int width) {
  const std::uint16_t line = Color565(kit::kBlack);
  const int right = box.left + box.width - width;
  const int bottom = box.top + box.height - width;
  canvas.Fill({.left = box.left, .top = box.top, .width = box.width, .height = width}, line);
  canvas.Fill({.left = box.left, .top = bottom, .width = box.width, .height = width}, line);
  canvas.Fill({.left = box.left, .top = box.top, .width = width, .height = box.height}, line);
  canvas.Fill({.left = right, .top = box.top, .width = width, .height = box.height}, line);
}

}  // namespace

void DrawFrameLine(Canvas &canvas, const Rect &frame) { DrawOutline(canvas, frame, kit::kFrameLine); }

void DrawFocusRing(Canvas &canvas, const Rect &around) {
  const int out = kit::kFocusGap + kit::kFocusRing;
  DrawOutline(canvas,
              {.left = around.left - out,
               .top = around.top - out,
               .width = around.width + (kSides * out),
               .height = around.height + (kSides * out)},
              kit::kFocusRing);
}

}  // namespace prvsly::nextstep
