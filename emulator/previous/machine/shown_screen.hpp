/**
 * @file shown_screen.hpp
 * @brief Which of the pictures a test waits for the NeXT's picture shows:
 *        NeXTSTEP's Workspace, its Power panel, or neither.
 *
 * The front end looks at the NeXT's picture once a second while the NeXT
 * runs (`LookAtScreen()` in `front_end.cpp`) and publishes the answer with
 * the NeXT's run (`NoteScreen()` in `state.hpp`), so a test waits for the
 * Workspace or the Power panel on the admin's state events, without a
 * screenshot. The parts it looks for are the pixels `tests/pi/screens.json`
 * names, generated into `prvsly_screen_parts.hpp`
 * (`scripts/build/screen_parts.py`), so the kernel and `tests/pi/screens.py`
 * tell a picture by the same pixels.
 *
 * Pure, so `shown_screen_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_MACHINE_SHOWN_SCREEN_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_MACHINE_SHOWN_SCREEN_HPP_

#include "core/next/next_screen.hpp"
#include "core/picture/find_part.hpp"

namespace prvsly::machine {

/** @brief The parts of NeXTSTEP's screen `ScreenOf()` tells a picture by. */
struct ScreenParts {
  /// The Workspace menu's title bar, which stands at the picture's top left
  /// while the Workspace is the active application; empty, never found, by
  /// default.
  Rgb565Area workspace_title{};
  /// The Power panel's title, which stands wherever NeXTSTEP places the
  /// panel; empty, never found, by default.
  Rgb565Area power_panel_title{};
};

/**
 * @brief Which of the pictures a test waits for a picture of the NeXT's
 *        screen shows.
 *
 * The Power panel is looked for first, because NeXTSTEP 2.2 leaves the
 * Workspace menu at the top left while its panel is in front
 * (`test_the_power_panel_of_nextstep_2_2_is_found` in
 * `tests/pi/screens_test.py`). The search for the panel reads the whole
 * picture, so it runs every look, also while the Workspace is in front.
 *
 * @param picture The NeXT's picture.
 * @param parts The parts to look for.
 * @return `next::Screen::PowerPanel` where `parts.power_panel_title` stands
 *         anywhere in @p picture (`ContainsPart()`); otherwise
 *         `next::Screen::Workspace` where its top left corner is
 *         `parts.workspace_title`, pixel for pixel; `next::Screen::Other`
 *         where neither does, and for an empty picture.
 */
[[nodiscard]] next::Screen ScreenOf(const Rgb565Area &picture, const ScreenParts &parts);

}  // namespace prvsly::machine

#endif  // PRVSLY_EMULATOR_PREVIOUS_MACHINE_SHOWN_SCREEN_HPP_
