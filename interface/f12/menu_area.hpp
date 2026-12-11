/**
 * @file menu_area.hpp
 * @brief How large the Control Board's picture is on a display, and at which whole
 *        multiple the display shows it.
 *
 * The menu is drawn at one pixel a point into a picture as large as the
 * display divided by a whole scale, so the Pi shows it sharp at that scale
 * (`av::BorderPicture()` in `core/picture/view_layout.hpp`). The scale is the
 * display's rows divided by `kScaleRows`, at least `1`, and the picture's sides
 * stay between the mockup's `kPictureWidth` by `kPictureHeight` and the NeXT
 * screen's `kAreaWidthMax` by `kAreaHeightMax`. Its menu and panels stay where
 * the mockup puts them, at the top left, and the questions, choosers and
 * messages stand where `ask.css` puts them in a larger window: across its
 * middle, a tenth of its height from its top (`AttentionOffset()`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_MENU_AREA_HPP_
#define PRVSLY_INTERFACE_F12_MENU_AREA_HPP_

#include "interface/f12/menu_layout.hpp"
#include "interface/nextstep/canvas.hpp"

#include <algorithm>

namespace prvsly::f12 {

/// The display's rows for each step of the menu's scale: `600`, the mockup's
/// height, so a display of `1200` rows or more shows it twice as large.
constexpr int kScaleRows = 600;
/// The smallest scale, `1`, which a display of fewer than `kScaleRows` rows,
/// or none, takes too.
constexpr int kScaleMin = 1;
/// The widest the menu's picture grows: `1120` pixels, the NeXT screen's
/// width.
constexpr int kAreaWidthMax = 1120;
/// The highest it grows: `832` rows, the NeXT screen's height.
constexpr int kAreaHeightMax = 832;
/// The parts of the picture's height above a question's top: `10`, as
/// `ask.css` puts it at `10vh`.
constexpr int kAttentionTopParts = 10;
/// The parts the width beyond the mockup's is cut into, one left and one
/// right of a question: `2`, as `ask.css` centers it.
constexpr int kAttentionSideParts = 2;

/** @brief A size in pixels: a display's, or the menu's picture's. */
struct MenuSize {
  int width = 0;   ///< Its columns, from `0`; `0` by default, for no display.
  int height = 0;  ///< Its rows, likewise.
};

/**
 * @brief The whole multiple a display shows the menu's picture at.
 * @param display The display's size; `0` by `0` for none.
 * @return Its rows divided by `kScaleRows`, rounded down, and at least
 *         `kScaleMin`.
 */
[[nodiscard]] constexpr int MenuScale(MenuSize display) { return std::max(kScaleMin, display.height / kScaleRows); }

/**
 * @brief How large the menu's picture is on a display.
 * @param display The display's size; `0` by `0` for none.
 * @return Each side of the display divided by `MenuScale()`, rounded down,
 *         and kept from `kPictureWidth` to `kAreaWidthMax` across and from
 *         `kPictureHeight` to `kAreaHeightMax` down; `kPictureWidth` by
 *         `kPictureHeight` without a display.
 */
[[nodiscard]] constexpr MenuSize MenuArea(MenuSize display) {
  const int scale = MenuScale(display);
  return {.width = std::clamp(display.width / scale, kPictureWidth, kAreaWidthMax),
          .height = std::clamp(display.height / scale, kPictureHeight, kAreaHeightMax)};
}

/**
 * @brief How far a question, a chooser or a message stands from where the
 *        mockup's `kPictureWidth` by `kPictureHeight` picture puts it.
 *
 * Their layouts (`QuestionLayout()`, `ChooserLayout()`, `MessageLayout()`) are
 * measured in the mockup's picture, which `ask.css` centers across and tops at
 * a tenth of its height. The menu draws them and hit-tests them moved by this.
 *
 * @param area The menu's picture's size, from `MenuArea()`.
 * @return Half the width beyond `kPictureWidth` across, and a
 *         `kAttentionTopParts`th of the height beyond `kPictureHeight` down,
 *         each rounded down; `0`, `0` in the mockup's size.
 */
[[nodiscard]] constexpr nextstep::Point AttentionOffset(MenuSize area) {
  return {.column = (area.width - kPictureWidth) / kAttentionSideParts, .row = (area.height - kPictureHeight) / kAttentionTopParts};
}

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_MENU_AREA_HPP_
