/**
 * @file button.cpp
 * @brief A button of the kit: see `button.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/nextstep/button.hpp"

#include "interface/nextstep/edges.hpp"
#include "interface/nextstep/pictures.hpp"
#include "interface/nextstep/text.hpp"

#include "prvsly_kit_pictures.hpp"
#include "prvsly_kit_tokens.hpp"

#include <cmath>

namespace prvsly::nextstep {

namespace {

/// A button's words: the kit's text, regular, in black.
constexpr TextStyle kLabelStyle{.weight = Weight::Regular, .size = kit::kTextSize, .color = kit::kBlack};

/**
 * @brief How wide a button is laid out, before its box is put on pixels.
 * @param button The button.
 * @return Its width to a fraction, its edge included.
 */
float LaidOutWidth(const Button &button) {
  float content = TextWidth(button.label, kLabelStyle);
  if (button.returns) {
    content += static_cast<float>(kit::kReturnGap + kit::kReturnKey.width);
  }
  return content + static_cast<float>(kSides * (kit::kEdgeBorder + kit::kButtonPadInline));
}

}  // namespace

int ButtonWidth(const Button &button) { return static_cast<int>(std::lround(LaidOutWidth(button))); }

int ButtonHeight() { return NormalLineHeight(kLabelStyle) + (kSides * (kit::kEdgeBorder + kit::kButtonPadBlock)); }

void DrawButton(Canvas &canvas, Point top_left, const Button &button) {
  const Rect box{.left = top_left.column, .top = top_left.row, .width = ButtonWidth(button), .height = ButtonHeight()};
  const bool pressed = button.state == ButtonState::Pressed;
  canvas.Fill(box, Color565(kit::kLight));
  DrawEdge(canvas, box, pressed ? Edge::Sunken : Edge::Raised);
  // Pressed, the padding grows above and to the left by the press and
  // shrinks below and to the right, so the words move and the box doesn't.
  // The line stands lifted by the kit's cap lift, which the padding below
  // gives back, so the capitals stand in the middle of the face.
  const int shift = pressed ? kit::kButtonPress : 0;
  const float column = static_cast<float>(box.left + kit::kEdgeBorder + kit::kButtonPadInline + shift);
  const auto line_top = static_cast<float>(box.top + kit::kEdgeBorder + kit::kButtonPadBlock - kit::kCapLift + shift);
  const TextStyle words{.weight = kLabelStyle.weight,
                        .size = kLabelStyle.size,
                        .color = button.state == ButtonState::Disabled ? kit::kDark : kit::kBlack};
  const int baseline = BaselineRow({.top = line_top, .height = NormalLineHeight(words)}, words);
  const float width = DrawText(canvas, {.column = column, .row = baseline}, button.label, words);
  if (button.returns) {
    // The symbol is an inline box standing on the baseline, its foot dropped
    // by the kit's drop, and a browser puts it on the nearest pixel across.
    const auto left = static_cast<int>(std::lround(column + width + static_cast<float>(kit::kReturnGap)));
    DrawPicture(canvas, {.column = left, .row = baseline - kit::kReturnKey.height + kit::kReturnDrop}, kit::kReturnKey);
  }
}

}  // namespace prvsly::nextstep
