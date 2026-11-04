/**
 * @file menu_front.h
 * @brief The F12 menu's turn on the emulator's thread: its picture in place
 *        of the NeXT's, and the keys until it closes.
 *
 * A test kernel opens it for F12 in place of the menu of `src/port/menu.c`
 * (`prvsly_front_menu()`), until P068 binds every panel's values to the
 * settings, and a message why the NeXT stopped opens it for F12 and
 * Previously Menu... (`message_front.h`, through `menu_run.hpp`). The
 * Machine and Startup panels show and change Previous's settings, the
 * Display and Sound panels Previously's own and the volume, the Disks panel
 * the drives, whose Insert Disk... browses the card's folders and puts the
 * image chosen into the drive shown; the Network panel's values change
 * nothing yet. Restart NeXT, Restart
 * Previously and Power Off act as their entries say, and the Sound panel's
 * buttons play their test tones.
 *
 * This header is C, for the front end's C as much as the interface's C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_MENU_FRONT_H_
#define PRVSLY_INTERFACE_F12_MENU_FRONT_H_

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Runs the F12 menu, the NeXT paused, until it closes.
 *
 * The Machine and Startup panels' values are filled from Previous's
 * settings as it opens (`menu_settings.hpp`), and the settings they choose
 * are written back once as it closes, before Restart NeXT, Restart
 * Previously or Power Off is done, so the NeXT restarts once at most. The
 * Display and Sound panels' values are filled from Previously's settings
 * and the volume; a change is set as it is made, the picture's size, the
 * display's mode and the volume take effect at once, and the settings file
 * is saved once as the menu closes. The
 * menu's 800 by 600 picture takes the NeXT's place on the display
 * (`prvsly_picture_replace()` in `host/picture.h`) and is drawn again after
 * each key or click that moves the focus or changes a value. NeXTSTEP's
 * arrow follows the mouse over it (`menu_pointer.hpp`), and a press of the
 * left button clicks at its tip (`menu_target.hpp`); the pointer moved with
 * the button held drags the slider the press was on, until it lets go. It closes for F12, for
 * Escape in the menu, for Hide, after Restart NeXT, Restart Previously or
 * Power Off, and while a request waits (`prvsly_next_pending_requests()`),
 * and the NeXT's picture shows again. The keys are read with the US
 * keyboard's layout (`core/input/us_layout.hpp`). Without the memory for its
 * picture the menu logs so and doesn't open.
 */
void prvsly_f12_menu(void);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_INTERFACE_F12_MENU_FRONT_H_ */
