/**
 * @file popup.hpp
 * @brief A pop-up list of the kit: its button, labeled with the choice and
 *        marked with NeXT's pop-up mark, and the list of choices that comes
 *        up over it.
 *
 * As the admin draws `nx-popup` (`design/kit/popup.css` and
 * `design/kit/popup.js`): the button is a button of the kit, its label at the
 * left and the mark at the right, a raised box of `kPopUpMarkWidth` by
 * `kPopUpMarkHeight` with its shadow two pixels to the right and down. The
 * list's rows are a menu's entries (`menu.hpp`), as NeXTSTEP drew a pop-up
 * list, as wide as the widest of them and never narrower than the button. It
 * stands where the chosen row lies over the button, its middle on the
 * button's, and is held inside the room it is shown in, which moves the
 * chosen row off the button near an edge as the kit's does.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_NEXTSTEP_POPUP_HPP_
#define PRVSLY_INTERFACE_NEXTSTEP_POPUP_HPP_

#include "interface/nextstep/canvas.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::nextstep {

/// The pop-up mark's width, its edge included: `9` pixels, as
/// `nx-popup .popup-mark` sets it from chapter 7's figure.
inline constexpr int kPopUpMarkWidth = 9;
/// Its height: `6` pixels.
inline constexpr int kPopUpMarkHeight = 6;
/// How far its shadow stands to the right of it and under it, and the room
/// the mark leaves for it there: `2` pixels, its `margin` and `box-shadow`.
inline constexpr int kPopUpMarkShadow = 2;

/** @brief A pop-up list's button. */
struct PopUpButton {
  /// The choice it is labeled with, UTF-8; empty by default. One wider than
  /// the room left of the mark is cut with `kEllipsis`.
  std::string_view label{};
  /// Whether there is nothing to choose between, which grays the label and
  /// the mark as `.popup-button:disabled` does; `false` by default.
  bool disabled = false;
};

/**
 * @brief Draws a pop-up list's button.
 * @param canvas Where; what falls outside it is left out.
 * @param box The button, as the layout measures it, its raised edge on its
 *        outermost pixels; `ButtonHeight()` tall in the kit.
 * @param button Its label and whether it is disabled.
 */
void DrawPopUpButton(Canvas &canvas, const Rect &box, const PopUpButton &button);

/**
 * @brief Where the list of a pop-up list stands while it is up.
 * @param button The button, where it is drawn.
 * @param rows The choices, from the top; each is a row `kit::kRow` tall.
 * @param chosen The row that lies over the button, from `0`; one past the
 *        last counts as the last.
 * @param room What the list is held inside: the whole picture.
 * @return Its pixels: as wide as the widest row as a menu's entry
 *         (`EntryWidth()`) and at least the button, as tall as its rows, the
 *         chosen row's middle on the button's, then moved no further than
 *         keeps it inside @p room, at its left and top where it is larger.
 */
[[nodiscard]] Rect PopUpListRect(const Rect &button, std::span<const std::string_view> rows, std::size_t chosen, const Rect &room);

/**
 * @brief Draws the list of a pop-up list, its rows as a menu's entries.
 * @param canvas Where; what falls outside it is left out.
 * @param list Where it stands (`PopUpListRect()`).
 * @param rows The choices, from the top.
 * @param lit The row lit white, the one under the pointer or the keyboard;
 *        none for none.
 */
void DrawPopUpList(Canvas &canvas, const Rect &list, std::span<const std::string_view> rows, std::optional<std::size_t> lit);

/**
 * @brief The row of a pop-up list a pixel lies in.
 * @param list Where the list stands (`PopUpListRect()`).
 * @param rows How many rows it has.
 * @param pixel The pixel.
 * @return The row, from `0`; none for a pixel outside the list.
 */
[[nodiscard]] std::optional<std::size_t> PopUpRowAt(const Rect &list, std::size_t rows, Point pixel);

}  // namespace prvsly::nextstep

#endif  // PRVSLY_INTERFACE_NEXTSTEP_POPUP_HPP_
