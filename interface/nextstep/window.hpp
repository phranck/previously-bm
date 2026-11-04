/**
 * @file window.hpp
 * @brief A window of the kit: its frame, its face, and its title bar with
 *        both buttons and its title.
 *
 * As the admin draws `nx-window` (`design/kit/window.css` and
 * `design/kit/base.css`), every measure out of the kit's tokens
 * (`prvsly_kit_tokens.hpp`): the black frame line, a ledge of the window's
 * gray, the bar's rows in the color stops of an active or an inactive
 * window, the miniaturize button at its left and the close button at its
 * right, and the title between them in bold white, centered as a browser
 * centers it. And an attention panel, `nx-ask .panel`: the same frame and
 * bar without the buttons and the title, and the shadow it casts.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_NEXTSTEP_WINDOW_HPP_
#define PRVSLY_INTERFACE_NEXTSTEP_WINDOW_HPP_

#include "interface/nextstep/canvas.hpp"

#include <string_view>

namespace prvsly::nextstep {

/** @brief Whether a window is the one in front. */
enum class WindowState {
  Active,    ///< In front: a black bar (`kit::kTitleActive`).
  Inactive,  ///< Behind another: a dark gray bar (`kit::kTitleInactive`).
};

/**
 * @brief Draws a window: its frame, its face and its title bar.
 * @param canvas Where; what falls outside it is left out.
 * @param frame The window, its frame line on its outermost pixels. The bar
 *        and its buttons are drawn at the kit's sizes whatever its size.
 * @param title UTF-8, between the buttons. One wider than the room there
 *        begins at the room's left and runs on, as a browser sets it.
 * @param state Whether it is the one in front.
 */
void DrawWindow(Canvas &canvas, const Rect &frame, std::string_view title, WindowState state);

/**
 * @brief Draws an attention panel, as the admin draws `nx-ask .panel`: the
 *        shadow it casts on what is under it, its frame, its face, and the
 *        bar of the window in front with neither button nor title, since an
 *        attention panel can't be closed or put away, only answered.
 * @param canvas Where; what falls outside it is left out.
 * @param frame The panel, its frame line on its outermost pixels; the shadow
 *        falls outside it, right and down.
 */
void DrawAttentionPanel(Canvas &canvas, const Rect &frame);

}  // namespace prvsly::nextstep

#endif  // PRVSLY_INTERFACE_NEXTSTEP_WINDOW_HPP_
