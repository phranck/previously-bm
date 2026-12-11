/**
 * @file menu_picture.hpp
 * @brief The Control Board drawn into its picture, from 800 by 600 to 1120 by
 *        832 (`menu_area.hpp`).
 *
 * The kit's desk, the menu at the upper left with its lit entry, the panels
 * open beside it, each where it stands and the key window in front with a
 * black title bar, the others behind it with a dark gray one, every control
 * as the values have it and the keyboard's ring where the key window has the
 * focus, a pop-up list over everything while it is up, and an attention
 * panel over them while one asks; a message why the NeXT stopped is the desk and its attention
 * panel alone. Every part stands where the approved mockup puts it
 * (`menu_layout.hpp`) and is drawn by `interface/nextstep/` as the admin's
 * kit draws it. The front end shows the picture in place of the NeXT's
 * (`prvsly_picture_replace()` in `host/picture.h`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_MENU_PICTURE_HPP_
#define PRVSLY_INTERFACE_F12_MENU_PICTURE_HPP_

#include "host/system.h"
#include "interface/f12/menu_area.hpp"
#include "interface/f12/menu_input.hpp"
#include "interface/f12/menu_layout.hpp"
#include "interface/f12/menu_structure.hpp"
#include "interface/f12/menu_values.hpp"
#include "core/next/next_browser.hpp"
#include "interface/nextstep/browser.hpp"
#include "interface/nextstep/canvas.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::f12 {

/** @brief What the menu shows that only the running machine knows. */
struct MenuTexts {
  /// Each reading's text, by `Setting`: the machine, the ROM,
  /// the speed, the display, the address, the board. An empty one shows the
  /// mockup's sample in its place, all empty by default.
  std::array<std::string_view, kSettings> readings{};
  /// The ROM the Machine panel shows beside its ROM choices: the one chosen
  /// for the machine the panel has chosen, while the Info panel's ROM
  /// reading (`readings`) names the one the NeXT runs, so both panels open
  /// at once show each its own. Empty by default, which shows the ROM
  /// reading there too.
  std::string_view chosen_rom{};
  /// A note's words given at run time, by the `Setting` the note is bound
  /// to, such as how the admin password's request stands under its first
  /// entry. An empty one shows the mockup's words, all empty by default.
  std::array<std::string_view, kSettings> notes{};
  /// Each core's share of the last interval, from `0` to `1`, by the
  /// `Setting` of the row of lamps that shows it (`Setting::Core0` to
  /// `Setting::Core3`); none lights no lamp, and none is the default.
  std::array<std::optional<double>, kSettings> shares{};
  /// The load's samples, which its chart shows a column each, the oldest
  /// first and the newest at the right; none where none was taken. None by
  /// default, which lights no lamp.
  std::span<const std::optional<double>> load_history{};
  /// How many cores the load is read against: the least the load chart's top
  /// stands for, its lamps orange above `kit::kLoadWarmShare` of them and red
  /// above them all. `0`, the default, lights no lamp of the chart.
  std::size_t load_cores = 0;
  /// The disk in each drive of the Disks panel's list, by row; a row past
  /// these, or an empty one, says `"empty"`. None by default.
  std::span<const std::string_view> drive_disks{};
  /// The Wi-Fi networks in reach, as the Network panel lists them; none by
  /// default.
  std::span<const std::string_view> networks{};
  /// What stands beside each of them, at the right of its row in the small
  /// type, as `"secure, strong"` (`NetworkNote()` in `menu_settings.hpp`); a
  /// row past these, or an empty one, shows none. None by default.
  std::span<const std::string_view> network_notes{};
  /// What the Info panel's portrait says under the drawing, a line each from
  /// the top: the product, its release and the Control Board's release, as
  /// `"Previously BM"`, `"0.2.1"` and `"F12 Menu 1.0.0"`. An empty one draws
  /// nothing on its line, and all are empty by default.
  std::array<std::string_view, kPortraitLines> portrait{};
  /// The board Previously runs on, whose drawing the Info panel's portrait
  /// shows: the Pi 4's, the Pi 5's, the Compute Module 4's or 5's, and the
  /// Pi 5's for any other. `PRVSLY_BOARD_OTHER` by default.
  prvsly_board board = PRVSLY_BOARD_OTHER;
  /// What New Blank Disk... says under its name while it writes a disk, as
  /// `"Writing blank660.sd: 42 %"`. While it is not empty the picture shows
  /// that panel, over the Disks panel, with both buttons disabled and no focus
  /// ring, whether the input has closed it or not. Empty by default: nothing
  /// is being written.
  std::string_view writing{};
};

/// The word a drive with no disk shows in the Disks panel's list: `"empty"`,
/// the mockup's.
constexpr std::string_view kNoDisk = "empty";

/** @brief Where the picture draws an attention panel's two buttons. */
struct QuestionButtons {
  nextstep::Rect safe{};    ///< The safe one's, Cancel for a question, left of the acting one; nothing by default.
  nextstep::Rect acting{};  ///< The acting button's, at the row's right; nothing by default.
};

/**
 * @brief Where the picture draws an attention panel's buttons: both at the
 *        right of the row its layout lays its buttons in, the acting one last
 *        and the kit's gap between them, each as wide as its words and its
 *        Return-key symbol make it, so a longer word moves the safe one left.
 *        A click finds them here.
 * @param layout Where its parts stand: `QuestionLayout()` or
 *        `MessageLayout()` (`menu_layout.hpp`).
 * @param question The question or message.
 * @return Both buttons' pixels; nothing for a layout without buttons.
 */
QuestionButtons QuestionButtonsOf(const PanelLayout &layout, const Question &question);

/**
 * @brief The browser's columns as the kernel draws and clicks them: the
 *        words, folders and choice of each column of the path, and which of
 *        them show.
 *
 * It points into the browser it was made from, so it is valid until that
 * browser opens a folder or chooses.
 */
class BrowserShown {
public:
  /**
   * @brief The columns of a browser.
   * @param browser The browser.
   * @param focused Whether the keyboard is at it, which rings the list of its
   *        active column.
   */
  BrowserShown(const next::CardBrowser &browser, bool focused);

  /**
   * @brief The columns for the kit's browser.
   * @return Every column of the path, and the first in view.
   */
  [[nodiscard]] nextstep::BrowserView View() const { return {.columns = std::span{m_Columns}.first(m_nColumns), .first = m_nFirst}; }

private:
  std::array<nextstep::BrowserColumn, next::kBrowserDepth> m_Columns{};  ///< The first `m_nColumns` count; none at the start.
  std::size_t m_nColumns = 0;                                            ///< The columns of the path; none at the start.
  std::size_t m_nFirst = 0;                                              ///< The first in view; `0` at the start.
};

/**
 * @brief Where the browser or the list of a chooser stands.
 * @param layout The chooser's layout (`ChooserLayout()`).
 * @return Its box in pixels; nothing for a layout with neither.
 */
nextstep::Rect ChooserChoicesBox(const PanelLayout &layout);

/**
 * @brief How many rows a column of the chooser's browser, or its list of
 *        sizes, shows at once.
 * @param layout The chooser's layout.
 * @return The whole rows its lists show; `1` for a layout with neither.
 */
std::size_t ChooserRowsInView(const PanelLayout &layout);

/**
 * @brief How many rows a panel's selection list shows at once, which it
 *        shows without scrolling: the Disks panel's drives, the Network
 *        panel's networks.
 * @param panel The panel.
 * @param setting The list's value, `Setting::Drive` or
 *        `Setting::WifiNetwork`.
 * @return The whole rows its box shows; `0` for a panel without such a list.
 */
std::size_t PanelListRowsInView(PanelId panel, Setting setting);

/** @brief The pop-up list that is up, where the picture draws it and a click
 *         finds its rows. */
struct PopUpShown {
  nextstep::Rect list{};                       ///< Where the list stands in the picture; nothing by default.
  std::span<const std::string_view> rows{};    ///< Its rows, the options its control offers now; none by default.
};

/**
 * @brief The pop-up list that is up (`MenuInput::PopUp()`), over its button
 *        in the key window wherever that panel stands.
 * @param input Which list is up and the key window.
 * @param values The values, for the choice its chosen row lies over the
 *        button by and where the panel stands.
 * @param area The picture's size, from `MenuArea()`, which the list is held
 *        inside (`nextstep::PopUpListRect()`).
 * @return The list; none while no list is up.
 */
std::optional<PopUpShown> PopUpShownOf(const MenuInput &input, const MenuValues &values, MenuSize area);

/**
 * @brief Draws the menu as it stands.
 * @param canvas The picture, as large as `MenuArea()` makes it, at least
 *        `kPictureWidth` by `kPictureHeight`: the desk fills it, the menu and
 *        its panels stand at its top left, or each where it was moved to, and
 *        a question or a chooser stands moved by `AttentionOffset()`.
 * @param input Where the focus is: the lit entry, the open panels front to
 *        back, the focused control, the question asked.
 * @param values What each control shows.
 * @param texts What the readings and lists show.
 */
void DrawMenuPicture(nextstep::Canvas &canvas, const MenuInput &input, const MenuValues &values, const MenuTexts &texts);

/**
 * @brief Draws a message why the NeXT stopped: the kit's desk alone, without
 *        the menu, and the attention panel over it, as the mockup has it
 *        (`docs/f12-mockup/desk.html`).
 * @param canvas The picture, as large as `MenuArea()` makes it, at least
 *        `kPictureWidth` by `kPictureHeight`: the desk fills it, and the
 *        attention panel stands moved by `AttentionOffset()`.
 * @param layout Where its parts stand (`MessageLayout()` in
 *        `menu_layout.hpp`).
 * @param message What it says and offers (`MessageFor()` in
 *        `menu_message.hpp`).
 * @param acting_focused Whether the keyboard is at the acting button rather
 *        than the safe one.
 * @param share How far a progress bar the layout has is filled, from `0` to
 *        `1` (`Message::share`); none draws its well empty.
 */
void DrawMessagePicture(nextstep::Canvas &canvas, const PanelLayout &layout, const Question &message, bool acting_focused,
                        std::optional<double> share);

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_MENU_PICTURE_HPP_
