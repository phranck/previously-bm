/**
 * @file menu_target.hpp
 * @brief What a click on the Control Board's picture lands on.
 *
 * The picture's parts stand where the approved mockup puts them
 * (`menu_layout.hpp`) and are drawn by `menu_picture.hpp`; a click finds
 * them in the same places, through the same functions, and `MenuInput::Click()`
 * does what the click asks of the one it lands on.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_MENU_TARGET_HPP_
#define PRVSLY_INTERFACE_F12_MENU_TARGET_HPP_

#include "interface/f12/menu_area.hpp"
#include "interface/f12/menu_input.hpp"
#include "interface/f12/menu_values.hpp"
#include "interface/nextstep/canvas.hpp"

namespace prvsly::f12 {

/**
 * @brief What lies under a pixel of the menu's picture.
 *
 * While a question is asked only its two buttons are there to click
 * (`QuestionButtonsOf()`). Otherwise the front one of the open panels under
 * the pixel, where each stands (`PanelFrame()`), which lie over the menu's
 * entries and the key window over the others: its close button, its title
 * bar, which drags it (`panel_place.hpp`), a part of the key window showing a
 * control that is there now, or anywhere else in a panel behind the key
 * window; or else an entry of the menu. A part is: a radio button with its
 * option, a switch, a slider with the step nearest the pixel, the figure
 * beside it, a cell, a list's row, an entry, a pop-up list's button, the
 * map with the zone of the city nearest the pixel, a button. A label, a
 * reading, a group's groove, a map's bezel, a note and the portrait are
 * nothing. While a pop-up list is up, everything is its row under the pixel
 * or none (`Target::Kind::PopUpRow`).
 * A question and a chooser stand moved by `AttentionOffset()` in a picture
 * larger than the mockup's, as `DrawMenuPicture()` draws them.
 *
 * @param input Where the focus is: the panels open, the key window, the
 *        question asked.
 * @param values The values: the drive chosen, the resolution choice, the
 *        rows of a list.
 * @param area The picture's size, from `MenuArea()`.
 * @param pixel The pixel, in the picture's columns and rows.
 * @return What it lands on; `Target::Kind::None` for nothing.
 */
Target TargetAt(const MenuInput &input, const MenuValues &values, MenuSize area, nextstep::Point pixel);

/**
 * @brief Where the pointer is while a slider is dragged: the dragged slider
 *        and the step its knob follows the pointer's column to; or the row of
 *        a pop-up list a press holds up.
 *
 * Only the pointer's column counts: the knob goes on following it when the
 * pointer leaves the slider above, below or past its ends, which are its
 * first and last steps.
 *
 * @param input Where the focus is, and the slider being dragged
 *        (`MenuInput::Dragging()`).
 * @param values The values, for how many steps the slider offers and where
 *        its panel stands.
 * @param area The picture's size, from `MenuArea()`.
 * @param pixel The pixel, in the picture's columns and rows.
 * @return The control with the step, as `TargetAt()` gives a press on a
 *         slider; while a pop-up list is up, its row under the pixel as
 *         `TargetAt()` gives it; `Target::Kind::None` while neither is on.
 */
Target DragTargetAt(const MenuInput &input, const MenuValues &values, MenuSize area, nextstep::Point pixel);

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_MENU_TARGET_HPP_
