/**
 * @file message_front.h
 * @brief The F12 menu's messages on the emulator's thread: why the NeXT
 *        stopped, in an attention panel on the desk alone.
 *
 * A test kernel shows them in place of the messages of `src/port/osd.c`
 * (`prvsly_front_stopped()` in `emulator/previous/machine/front_calls.h`),
 * as phranck approved them on November 1, 2026 (`docs/f12-mockup/desk.html`).
 *
 * This header is C, for the front end's C as much as the interface's C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_MESSAGE_FRONT_H_
#define PRVSLY_INTERFACE_F12_MESSAGE_FRONT_H_

#include "emulator/previous/machine/front_calls.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Shows why the NeXT stopped until it is answered, as
 *        `prvsly_front_stopped()` asks.
 *
 * The message's picture takes the NeXT's place on the display, the desk
 * without the menu and the attention panel over it (`menu_message.hpp`),
 * and NeXTSTEP's arrow follows the mouse over it (`front_picture.hpp`). It
 * is drawn again as the keyboard's ring moves. Switch NeXT On and Restart
 * NeXT end it for the NeXT to start again. Power Off Previously and Restart
 * Previously ask for the Pi to switch off or restart. Previously Menu...
 * opens the menu on the Machine panel and F12 opens the menu; once it
 * closes the NeXT starts again, or after Previous stopped the message shows
 * again. A request, from these or from the web UI, ends it at once
 * (`prvsly_next_pending_requests()`).
 *
 * @param stop Why.
 * @param why With `PRVSLY_STOP_PREVIOUS`, the reason, valid until it
 *        returns; `NULL` otherwise, and taken as empty.
 * @return `1` once shown and answered; `0` without the memory for its
 *         picture, which the log hears, and nothing is shown.
 */
int prvsly_f12_stopped(enum prvsly_stop stop, const char *why);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_INTERFACE_F12_MESSAGE_FRONT_H_ */
