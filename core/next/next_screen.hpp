/**
 * @file next_screen.hpp
 * @brief Which of the pictures a test waits for NeXTSTEP shows, and the
 *        stable name each has in the admin's state.
 *
 * The emulator looks at the NeXT's picture once a second while the NeXT runs
 * (`NoteScreen()` in `emulator/previous/machine/state.hpp`), and the admin
 * reads the result with the rest of the NeXT's run
 * (`admin::EmulatorSource::Run()` in
 * `interface/admin-emulator/emulator_source.hpp`), which knows nothing of
 * Previous. A test therefore waits for the Workspace or for the Power panel
 * on the admin's state events, without a screenshot.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NEXT_NEXT_SCREEN_HPP_
#define PRVSLY_CORE_NEXT_NEXT_SCREEN_HPP_

#include <cstdint>
#include <string_view>

namespace prvsly::next {

/** @brief Which of the pictures a test waits for NeXTSTEP shows; `Other` by default. */
enum class Screen : std::uint8_t {
  Other,       ///< Neither of the two below, as while the NeXT starts, is off, or runs another application in front.
  Workspace,   ///< The Workspace Manager is the active application: its menu's title bar stands at the top left.
  PowerPanel,  ///< The Power panel asks whether to turn the power off.
};

/**
 * @brief Gives the stable machine-readable name of a screen.
 * @param screen The screen value.
 * @return `other`, `workspace` or `power_panel`, which the admin's state and
 *         `tests/pi/` read; an empty view for an unknown value.
 */
[[nodiscard]] std::string_view ScreenName(Screen screen);

}  // namespace prvsly::next

#endif  // PRVSLY_CORE_NEXT_NEXT_SCREEN_HPP_
