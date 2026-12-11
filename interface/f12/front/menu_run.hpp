/**
 * @file menu_run.hpp
 * @brief The Control Board's turn, for the menu key (`prvsly_front_menu()` in
 *        `emulator/previous/machine/front_calls.h`, which `menu_front.cpp`
 *        answers) and for a message that opens it (`message_front.cpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_FRONT_MENU_RUN_HPP_
#define PRVSLY_INTERFACE_F12_FRONT_MENU_RUN_HPP_

#include "interface/f12/menu_structure.hpp"

#include <optional>

namespace prvsly::f12 {

/**
 * @brief Runs the Control Board, the NeXT paused, until it closes.
 *
 * The Machine and Startup panels show and change Previous's settings, the
 * Display and Sound panels Previously's own and the volume, the Disks panel
 * the drives, whose Insert Disk... browses the card's folders and puts the
 * image chosen into the drive shown, the Network panel Previously's
 * network settings and the Wi-Fi file (`PRVSLY_WIFI_CONFIG_PATH`), whose Scan
 * lists the networks in reach, and the Administration panel the web UI, its
 * address at each start and UTCP, and takes a new admin password, which Set
 * Password... hands to the running admin (`prvsly_admin_password_set()` in
 * `host/admin.h`). Restart NeXT, Restart Previously and Power
 * Off act as their entries say, and the Sound panel's buttons play their
 * test tones.
 *
 * The Machine and Startup panels' values are filled from Previous's
 * settings as it opens (`menu_settings.hpp`), and the settings they choose
 * are written back once as it closes, before Restart NeXT, Restart
 * Previously or Power Off is done, so the NeXT restarts once at most. The
 * Display and Sound panels' values are filled from Previously's settings
 * and the volume; a change is set as it is made, the picture's size, the
 * display's mode and the volume take effect at once, and the settings file
 * is saved once as the menu closes. The Network and Administration panels'
 * values are filled from Previously's settings and the Wi-Fi file; the time
 * zone, the web UI, its address at each start and UTCP are set as they
 * change, and the connection and the Wi-Fi file written as the menu closes,
 * Wi-Fi only with a network the Pi can join (`ConnectionToWrite()` in
 * `menu_settings.hpp`). UTCP takes effect at once, and all the others after
 * Previously restarts. Scan waits for the networks in reach
 * (`prvsly_wifi_scan()`). Both admin password entries are kept nowhere, and
 * are overwritten as the menu opens, as it closes, and once the admin has
 * the request; the note under New Password says how the request stands,
 * asked each round (`prvsly_admin_password_poll()`).
 *
 * The menu's picture, the display divided by a whole scale and from 800 by
 * 600 to 1120 by 832 (`menu_area.hpp`), takes the NeXT's place on the display
 * (`prvsly_picture_replace()` in `host/picture.h`) and is drawn again after
 * each key or click that moves the focus or changes a value. NeXTSTEP's
 * arrow follows the mouse over it (`menu_pointer.hpp`), and a press of the
 * left button clicks at its tip (`menu_target.hpp`); the pointer moved with
 * the button held drags the slider the press was on, until it lets go. It
 * closes for F12, for Escape in the menu, for Hide, after Restart NeXT,
 * Restart Previously or Power Off, and while a request waits
 * (`prvsly_next_pending_requests()`), and the NeXT's picture shows again.
 * From the moment its picture shows until the moment it goes, the admin's
 * structured state says the menu shows (`machine::SetMenuShown()` in
 * `emulator/previous/machine/state.hpp`).
 * The keys are read with the US keyboard's layout
 * (`core/input/us_layout.hpp`). Without the memory for its picture the menu
 * logs so and doesn't open.
 *
 * @param panel The panel to open beside the menu, its entry lit, as a
 *        message's Previously Menu... opens the Machine panel; none for the
 *        menu on the entry lit when it last closed.
 */
void RunMenu(std::optional<PanelId> panel);

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_FRONT_MENU_RUN_HPP_
