/**
 * @file button.hpp
 * @brief A button of the kit: plain, pressed or disabled, and carrying the
 *        Return-key symbol where Return presses it.
 *
 * As the admin draws `button` (`design/kit/panel.css`, `design/kit/base.css`
 * and, for the Return key, `design/kit/ask.css`): the window's gray inside
 * the raised edge, sunken while pressed with the words a pixel right and
 * down, the words in the kit's text on a line of `normal` height between the
 * padding, and the Return-key picture after them. Every measure is one of
 * the kit's tokens (`prvsly_kit_tokens.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_NEXTSTEP_BUTTON_HPP_
#define PRVSLY_INTERFACE_NEXTSTEP_BUTTON_HPP_

#include "interface/nextstep/canvas.hpp"

#include <string_view>

namespace prvsly::nextstep {

/** @brief How a button is drawn. */
enum class ButtonState {
  Plain,     ///< Raised, black words; the default.
  Pressed,   ///< Held down: sunken, its words a pixel right and down.
  Disabled,  ///< One that cannot be pressed now: raised, dark gray words.
};

/** @brief One button. */
struct Button {
  /// Its words, UTF-8; empty by default.
  std::string_view label{};
  /// How it is drawn; `ButtonState::Plain` by default.
  ButtonState state = ButtonState::Plain;
  /// Whether Return presses it, which adds the Return-key symbol after its
  /// words; `false` by default.
  bool returns = false;
};

/**
 * @brief How wide a button is drawn.
 * @param button The button; its words and whether it returns decide it.
 * @return Its pixels across, its edge included: the words and, for one that
 *         returns, the gap and the symbol, between the padding and the
 *         edge's border, rounded to the nearest pixel as a browser draws
 *         its box.
 */
[[nodiscard]] int ButtonWidth(const Button &button);

/**
 * @brief How tall a button is drawn: the same for every button.
 * @return Its pixels down, its edge included: a line of `normal` height of
 *         the kit's text between the padding and the edge's border, `25`
 *         for TeX Gyre Heros at `12` px, as WebKit draws it.
 */
[[nodiscard]] int ButtonHeight();

/**
 * @brief Draws a button, `ButtonWidth()` by `ButtonHeight()`.
 * @param canvas Where; what falls outside it is left out.
 * @param top_left Where its edge's top left pixel goes, any.
 * @param button The button.
 */
void DrawButton(Canvas &canvas, Point top_left, const Button &button);

}  // namespace prvsly::nextstep

#endif  // PRVSLY_INTERFACE_NEXTSTEP_BUTTON_HPP_
