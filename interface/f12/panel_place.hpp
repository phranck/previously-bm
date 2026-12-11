/**
 * @file panel_place.hpp
 * @brief Where a panel of the Control Board stands once it is dragged by its title
 *        bar, and how that place is kept in the settings file.
 *
 * A panel stands where the menu's layout puts it (`menu_layout.hpp`) until
 * its title bar is dragged. It then follows the pointer, wholly inside the
 * menu's picture, and the menu keeps where it was let go, one setting a panel
 * (`PRVSLY_SETTING_PANEL_INFO_AT` and the others in
 * `core/settings/settings.h`), so it opens there again, also after Previously
 * restarts. A place where the panel would not lie wholly inside the picture,
 * as after a smaller resolution, puts it back where the layout has it for as
 * long as it does not fit. The picture (`menu_picture.hpp`) draws the panel
 * at `PanelFrame()` and its parts moved by `PanelShift()`, and a click
 * (`menu_target.hpp`) finds them there.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_PANEL_PLACE_HPP_
#define PRVSLY_INTERFACE_F12_PANEL_PLACE_HPP_

#include "core/text/text_line.hpp"
#include "interface/f12/menu_area.hpp"
#include "interface/f12/menu_layout.hpp"
#include "interface/f12/menu_structure.hpp"
#include "interface/nextstep/canvas.hpp"

#include <optional>

namespace prvsly::f12 {

/** @brief A panel being dragged by its title bar, as the press found it. */
struct PanelDrag {
  PanelId panel = PanelId::Info;  ///< The panel; Info by default.
  nextstep::Rect frame{};         ///< Its frame as the bar was pressed (`PanelFrame()`); nothing by default.
  nextstep::Point pressed{};      ///< Where the pointer's tip was pressed, in the picture; its corner by default.
};

/**
 * @brief Where a panel's frame stands in the menu's picture.
 * @param layout The panel's layout as it is shown (`ShownLayoutOf()`).
 * @param place Where its frame's top left corner was left, in the picture;
 *        none for a panel never moved.
 * @param area The picture's size, from `MenuArea()`.
 * @return The layout's frame on whole pixels (`Snapped()`) moved to @p place
 *         where it lies wholly inside @p area there; the layout's frame
 *         without a place and while it does not fit.
 */
[[nodiscard]] nextstep::Rect PanelFrame(const PanelLayout &layout, std::optional<nextstep::Point> place, MenuSize area);

/**
 * @brief How far a panel's parts stand from where its layout puts them.
 * @param layout The panel's layout.
 * @param frame Where its frame stands (`PanelFrame()`).
 * @return The frame's top left corner less the layout's frame's, on whole
 *         pixels; `0`, `0` at the layout's place.
 */
[[nodiscard]] nextstep::Point PanelShift(const PanelLayout &layout, const nextstep::Rect &frame);

/**
 * @brief Where a dragged panel's frame goes as the pointer moves.
 * @param drag The panel's frame and the pointer's tip as its bar was pressed.
 * @param tip Where the pointer's tip is now, in the picture.
 * @param area The picture's size, from `MenuArea()`.
 * @return The frame's top left corner moved by as much as the pointer moved
 *         since the press, kept so the frame lies wholly inside @p area.
 */
[[nodiscard]] nextstep::Point DraggedPlace(const PanelDrag &drag, nextstep::Point tip, MenuSize area);

/**
 * @brief Reads a panel's place as the settings file holds it.
 * @param text The value, as `"312,60"`; `nullptr` for none.
 * @return Its column and row; none for `nullptr` and for anything but two
 *         whole numbers from `0`, in decimal, with one comma between and
 *         nothing else.
 */
[[nodiscard]] std::optional<nextstep::Point> ParsePanelPlace(const char *text);

/**
 * @brief Writes a panel's place as the settings file holds it.
 * @param place The place.
 * @return Its column, a comma and its row, as `"312,60"`, which
 *         `ParsePanelPlace()` reads back.
 */
[[nodiscard]] TextLine PanelPlaceTextOf(nextstep::Point place);

/**
 * @brief The key a panel's place is kept under in the settings file.
 * @param panel The panel, any.
 * @return Its key, as `PRVSLY_SETTING_PANEL_DISKS_AT`'s `"panel_disks_at"`.
 */
[[nodiscard]] const char *PanelPlaceKey(PanelId panel);

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_PANEL_PLACE_HPP_
