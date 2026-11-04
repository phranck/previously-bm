/**
 * @file menu_run.hpp
 * @brief The F12 menu's turn, for the menu key (`prvsly_f12_menu()` in
 *        `menu_front.h`) and for a message that opens it
 *        (`message_front.h`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_MENU_RUN_HPP_
#define PRVSLY_INTERFACE_F12_MENU_RUN_HPP_

#include "interface/f12/menu_structure.hpp"

#include <optional>

namespace prvsly::f12 {

/**
 * @brief Runs the F12 menu until it closes, as `prvsly_f12_menu()` says.
 * @param panel The panel to open beside the menu, its entry lit, as a
 *        message's Previously Menu... opens the Machine panel; none for the
 *        menu on the entry lit when it last closed.
 */
void RunMenu(std::optional<PanelId> panel);

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_MENU_RUN_HPP_
