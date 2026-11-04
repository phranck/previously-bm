/**
 * @file front_calls.h
 * @brief What the NeXT's machine asks of its front end: the menu, and the
 *        messages and notifications over the picture.
 *
 * The emulator is below the interface, so it calls these and the front end
 * defines them, as the machine defines `host/`'s: the menu and its
 * on-screen display (`src/port/menu.c` and `osd.c`) do, and a test kernel's
 * F12 menu shows the messages why the NeXT stopped
 * (`interface/f12/message_front.h`) and its boot screen the board and the
 * wordmark while the NeXT starts (`interface/boot/boot_front.h`).
 *
 * This header is C, for the front end's C as much as the emulator's C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_MACHINE_FRONT_CALLS_H_
#define PRVSLY_EMULATOR_PREVIOUS_MACHINE_FRONT_CALLS_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Runs the menu, the NeXT paused, until it closes. The front end
 *         opens it for the menu key, while the NeXT runs and while it waits
 *         to restart (`emulator/previous/machine/front_end.cpp`). */
void prvsly_front_menu(void);

/**
 * @brief Shows a message over the picture until `prvsly_front_close()`.
 *
 * The front end shows why the NeXT stopped or why Previous can't go on.
 *
 * @param text The message.
 */
void prvsly_front_message(const char *text);

/** @brief Takes a message away, if one is shown. */
void prvsly_front_close(void);

/** @brief Why the NeXT stopped, which says what its message offers
 *         (`prvsly_front_stopped()`). */
enum prvsly_stop {
	/** `0`: the NeXT switched itself off, by NeXTSTEP's Power Off or the
	    power key in its ROM monitor. */
	PRVSLY_STOP_SWITCHED_OFF = 0,
	/** `1`: its CPU halted, as it does with another machine's ROM. */
	PRVSLY_STOP_HALTED = 1,
	/** `2`: Previous can't go on, for the reason given. */
	PRVSLY_STOP_PREVIOUS = 2
};

/**
 * @brief Shows why the NeXT stopped in the front end's own panel, until it
 *        is answered.
 *
 * The NeXT is paused, and the display and the sound kept going. After the
 * NeXT switched itself off or halted it returns once the NeXT is to start
 * again, which the machine then does; after Previous stopped, only once
 * the Pi is asked to restart or switch off. Either way it returns as soon
 * as a request waits (`prvsly_next_pending_requests()`), and the caller
 * takes it up.
 *
 * @param stop Why.
 * @param why With `PRVSLY_STOP_PREVIOUS`, the reason, valid until it
 *        returns; `NULL` otherwise.
 * @return `1` once shown and answered; `0` where the front end has no such
 *         panel, as the menu of `src/port/menu.c` hasn't, and the machine
 *         then shows `prvsly_front_message()` and waits for a key itself.
 */
int prvsly_front_stopped(enum prvsly_stop stop, const char *why);

/**
 * @brief Draws the boot screen's next frame over the NeXT's picture, once a
 *        frame while the NeXT runs.
 *
 * A test kernel shows the boot screen so from the NeXT's first frame on,
 * the NeXT running on behind it, until its time is up
 * (`interface/boot/boot_front.h`); afterwards, and in a front end without
 * one, it does nothing.
 *
 * @param mode_changed When the display last changed its mode, in seconds
 *        (`prvsly_time()`), as `prvsly_display_match_rate()` said; `0` if it
 *        never did. A screen shows nothing for a while after a change, and
 *        the boot screen waits for it.
 */
void prvsly_front_boot_frame(double mode_changed);

/**
 * @brief Shows a line over the picture for 3 s (`osd_notify` in
 *        `src/port/osd.c`).
 *
 * The web UI's address, Previous's notices and a missing disk image are
 * shown so. A later line replaces it.
 *
 * @param text The line, cut to `62` characters.
 */
void prvsly_front_notify(const char *text);

/**
 * @brief Draws the line `prvsly_front_notify()` shows, once a frame, at the
 *        picture's bottom.
 * @param pixels The frame buffer, RGB565.
 * @param pitch Its pixels from line to line.
 * @param width The picture's width.
 * @param height Its height.
 * @return `1` if it drew over the picture, or just stopped doing so, and
 *         the front end then has the lines it covers copied again; `0` if
 *         not, with no line, and where the picture is too small for it.
 */
int prvsly_front_draw_notification(uint16_t *pixels, int pitch, int width, int height);

/**
 * @brief The lines at the picture's bottom the notification covers.
 * @return The lines: `28` (`OSD_OVERLAY_LINES` in `src/port/osd.h`), which
 *         the front end has copied anew after the notification.
 */
int prvsly_front_notification_lines(void);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_EMULATOR_PREVIOUS_MACHINE_FRONT_CALLS_H_ */
