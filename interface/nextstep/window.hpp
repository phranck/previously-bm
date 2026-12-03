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
 * bar without the buttons and the title, and the shadow it casts; and a
 * notification's panel, `nx-notification`, which adds the close button.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_NEXTSTEP_WINDOW_HPP_
#define PRVSLY_INTERFACE_NEXTSTEP_WINDOW_HPP_

#include "interface/nextstep/canvas.hpp"

#include "prvsly_kit_tokens.hpp"

#include <string_view>

namespace prvsly::nextstep {

/// An attention panel's name and a notification's headline stand at 14/11
/// of the kit's text, as `nx-ask .name` and `nx-notification .headline` set
/// them in the kit (`admin/interface/nextstep.css`): their capitals 14 pixels
/// tall where the message's are 11. The numerator of that share: `14`.
inline constexpr int kAttentionNameOver = 14;
/// Its denominator: `11`.
inline constexpr int kAttentionNameUnder = 11;
/// Their size in whole pixels: the share of the kit's text, rounded, `15`
/// for the kit's `12`.
inline constexpr int kAttentionNameSize =
    ((kit::kTextSize * kAttentionNameOver) + (kAttentionNameUnder / kSides)) / kAttentionNameUnder;
/// How far an attention panel's and a notification's shadow lies off it,
/// right and down: `4` pixels, the `box-shadow` of `nx-ask .panel` and
/// `nx-notification` in the kit, which writes it as a number rather than a
/// token. Whatever a panel covers reaches this far past its frame.
inline constexpr int kPanelShadowOffset = 4;

/** @brief Which of NeXTSTEP's three title bars a window wears. */
enum class WindowState {
  Key,       ///< The window typing goes to: a black face lit light gray (`kit::kTitleKey...`).
  Main,      ///< The window commands act on while a panel is key: a dark gray face (`kit::kTitleMain...`).
  Ordinary,  ///< Every other window: a light gray face lit white, a black title (`kit::kTitleOrdinary...`).
};

/**
 * @brief Where a window's title bar stands, which is drawn there and which a
 *        window is dragged by.
 * @param frame The window, its frame line on its outermost pixels.
 * @return The bar: inside the frame line and the ledge, as wide as the frame
 *         less both, and `kit::kTitleHeight` rows tall whatever the frame's
 *         height.
 */
[[nodiscard]] Rect TitleBarOf(const Rect &frame);

/**
 * @brief Where a window's close button stands, which is drawn there and which
 *        closes the window.
 * @param frame The window, its frame line on its outermost pixels.
 * @return The button: `kit::kWindowButton` pixels square, `kit::kTitleInset`
 *         in from the right of the title bar (`TitleBarOf()`), and centered
 *         in the bar's rows above its shadow.
 */
[[nodiscard]] Rect CloseButtonOf(const Rect &frame);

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

/**
 * @brief Draws a notification's panel, as the admin draws `nx-notification`:
 *        the attention panel's shadow, frame, face and bar, with the window's
 *        close button at the bar's right, because a notification is closed
 *        where a window is.
 * @param canvas Where; what falls outside it is left out.
 * @param frame The panel, its frame line on its outermost pixels; the shadow
 *        falls outside it, right and down.
 */
void DrawNotificationPanel(Canvas &canvas, const Rect &frame);

}  // namespace prvsly::nextstep

#endif  // PRVSLY_INTERFACE_NEXTSTEP_WINDOW_HPP_
