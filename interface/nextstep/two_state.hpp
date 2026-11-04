/**
 * @file two_state.hpp
 * @brief The kit's two two-state buttons, a switch and a radio button, with
 *        their words beside them.
 *
 * As the admin draws `label.two-state` (`design/kit/switches.css`):
 * NeXTSTEP's own bitmap of the button, off or on
 * (`prvsly_kit_pictures.hpp`), centered on a line of the kit's text, and
 * its words after the gap. Disabled, the words gray and the button stays as
 * it is: "Disabling greys the text and nothing else."
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_NEXTSTEP_TWO_STATE_HPP_
#define PRVSLY_INTERFACE_NEXTSTEP_TWO_STATE_HPP_

#include "interface/nextstep/canvas.hpp"

#include <string_view>

namespace prvsly::nextstep {

/** @brief Which of the two. */
enum class TwoStateKind {
  Switch,  ///< A setting on its own (`kit::kSwitch`, `kit::kSwitchOn`); the default.
  Radio,   ///< One of several (`kit::kRadio`, `kit::kRadioOn`).
};

/** @brief One switch or radio button and its words. */
struct TwoState {
  /// Its words, UTF-8; empty by default.
  std::string_view label{};
  /// Which of the two; `TwoStateKind::Switch` by default.
  TwoStateKind kind = TwoStateKind::Switch;
  /// Whether it is on; `false` by default.
  bool on = false;
  /// Whether it cannot be used now, which grays its words; `false` by
  /// default.
  bool disabled = false;
};

/**
 * @brief How wide a two-state button and its words are drawn.
 * @param button The button.
 * @return Its pixels across: the bitmap, the gap and the words, rounded to
 *         the nearest pixel.
 */
[[nodiscard]] int TwoStateWidth(const TwoState &button);

/**
 * @brief Draws a two-state button and its words, a line of the kit's text
 *        tall, `kit::kLine`.
 * @param canvas Where; what falls outside it is left out.
 * @param top_left Where the line's top left pixel goes, any.
 * @param button The button.
 */
void DrawTwoState(Canvas &canvas, Point top_left, const TwoState &button);

}  // namespace prvsly::nextstep

#endif  // PRVSLY_INTERFACE_NEXTSTEP_TWO_STATE_HPP_
