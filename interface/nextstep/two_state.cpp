/**
 * @file two_state.cpp
 * @brief The kit's switch and radio button: see `two_state.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/nextstep/two_state.hpp"

#include "interface/nextstep/pictures.hpp"
#include "interface/nextstep/text.hpp"

#include "prvsly_kit_pictures.hpp"
#include "prvsly_kit_tokens.hpp"

#include <cmath>

namespace prvsly::nextstep {

namespace {

/**
 * @brief A two-state button's bitmap.
 * @param button The button.
 * @return The picture for its kind, off or on.
 */
const kit::Picture &PictureOf(const TwoState &button) {
  if (button.kind == TwoStateKind::Radio) {
    return button.on ? kit::kRadioOn : kit::kRadio;
  }
  return button.on ? kit::kSwitchOn : kit::kSwitch;
}

/**
 * @brief The words' style.
 * @param button The button.
 * @return The kit's text, regular, black or, disabled, dark gray.
 */
TextStyle WordsStyle(const TwoState &button) {
  return {.weight = Weight::Regular, .size = kit::kTextSize, .color = button.disabled ? kit::kDark : kit::kBlack};
}

}  // namespace

int TwoStateWidth(const TwoState &button) {
  return static_cast<int>(
      std::lround(static_cast<float>(kit::kTwoState + kit::kTwoStateGap) + TextWidth(button.label, WordsStyle(button))));
}

void DrawTwoState(Canvas &canvas, Point top_left, const TwoState &button) {
  // Centered on the line, half a pixel down, which a browser rounds to one.
  const auto offset = static_cast<int>(std::lround(static_cast<float>(kit::kLine - kit::kTwoState) / static_cast<float>(kSides)));
  DrawPicture(canvas, {.column = top_left.column, .row = top_left.row + offset}, PictureOf(button));
  const TextStyle words = WordsStyle(button);
  DrawText(canvas,
           {.column = static_cast<float>(top_left.column + kit::kTwoState + kit::kTwoStateGap),
            .row = BaselineRow({.top = static_cast<float>(top_left.row), .height = kit::kLine}, words)},
           button.label, words);
}

}  // namespace prvsly::nextstep
