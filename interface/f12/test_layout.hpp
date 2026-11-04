/**
 * @file test_layout.hpp
 * @brief Where the tests of `interface/f12/` find a part of the menu's
 *        picture: its box, and the pixel in its middle. Only the tests
 *        include it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_TEST_LAYOUT_HPP_
#define PRVSLY_INTERFACE_F12_TEST_LAYOUT_HPP_

#include "core/next/next_folder.hpp"
#include "interface/f12/menu_input.hpp"
#include "interface/f12/menu_layout.hpp"
#include "interface/f12/menu_structure.hpp"
#include "interface/nextstep/canvas.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace prvsly::f12::testing {

/**
 * @brief The box of a panel's part.
 * @param layout The panel's layout.
 * @param kind The part's kind.
 * @param setting The value it shows.
 * @param option For a radio button, its option; `-1` for every other part.
 * @return Its box; nothing where the layout has no such part.
 */
inline Box BoxOf(const PanelLayout &layout, PartKind kind, Setting setting, int option) {
  const auto found = std::ranges::find_if(layout.parts, [&](const Part &part) {
    return part.kind == kind && part.setting == setting && part.option == option;
  });
  return found == layout.parts.end() ? Box{} : found->box;
}

/**
 * @brief The pixel in the middle of a box.
 * @param box The box.
 * @return It, the middle rounded down to a pixel.
 */
inline nextstep::Point Middle(const Box &box) {
  return {.column = static_cast<int>(std::floor(box.left + (box.width / 2.0F))),
          .row = static_cast<int>(std::floor(box.top + (box.height / 2.0F)))};
}

/**
 * @brief The pixel in the middle of a rectangle of whole pixels.
 * @param rect The rectangle.
 * @return It.
 */
inline nextstep::Point Middle(const nextstep::Rect &rect) {
  return {.column = rect.left + (rect.width / 2), .row = rect.top + (rect.height / 2)};
}

/**
 * @brief A card to browse: the root with the folders disks and roms, disks
 *        with a folder and two images, and a folder of one.
 * @param folder The folder from the card's root.
 * @param out Where its rows go.
 * @return `true` for the folders the card has, `false` for any other.
 */
inline bool ReadCard(std::string_view folder, next::CardFolder &out) {
  out.Clear();
  if (folder.empty()) {
    static_cast<void>(out.Add("disks", true));
    static_cast<void>(out.Add("roms", true));
  } else if (folder == "disks") {
    static_cast<void>(out.Add("nextstep", true));
    static_cast<void>(out.Add("blank.sd", false));
    static_cast<void>(out.Add("nextstep-3.3.img", false));
  } else if (folder == "disks/nextstep") {
    static_cast<void>(out.Add("nextstep-3.0.img", false));
  } else if (folder != "roms") {
    return false;
  }
  return true;
}

/**
 * @brief Opens a chooser from the Disks panel by a click on its button.
 * @param input The menu's input, over `ReadCard`.
 * @param action The button's action: `Action::InsertDisk` or `Action::NewBlankDisk`.
 * @return What the click did.
 */
inline Outcome OpenChooser(MenuInput &input, Action action) {
  input.Open();
  input.Show(PanelId::Disks);
  return input.Click({.kind = Target::Kind::Control, .control = ButtonOf(PanelId::Disks, action)});
}

}  // namespace prvsly::f12::testing

#endif  // PRVSLY_INTERFACE_F12_TEST_LAYOUT_HPP_
