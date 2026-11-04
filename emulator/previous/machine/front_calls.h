/**
 * @file front_calls.h
 * @brief What the NeXT's machine asks of its front end: the menu, and the
 *        messages and notifications over the picture.
 *
 * The emulator is below the interface, so it calls these and the front end
 * defines them, as the machine defines `host/`'s: the menu and its
 * on-screen display (`src/port/menu.c` and `osd.c`) do, and a test kernel's
 * F12 menu shows the messages why the NeXT stopped
 * (`interface/f12/message_front.h`) and the notifications over the picture
 * (`interface/f12/notification_front.h`), and its boot screen the board and
 * the wordmark while the NeXT starts (`interface/boot/boot_front.h`).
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

/** @brief What a notification over the picture tells of; each kind has its
 *         headline, its sign and its words in the mockup
 *         (`docs/f12-mockup/notify.html`). There is no default: whoever
 *         notifies names one. */
enum prvsly_notice {
	/** `0`: the admin's address, which opens it from any browser on the
	    network, and while the admin has no password the code it is claimed
	    with, on a line of its own. */
	PRVSLY_NOTICE_ADMIN = 0,
	/** `1`: a drive's disk image is not on the card, so the drive is
	    empty. */
	PRVSLY_NOTICE_MISSING_DISK = 1,
	/** `2`: a notice of Previous's own. */
	PRVSLY_NOTICE_PREVIOUS = 2
};

/** No drive: `-1`, the drive of a notification that isn't of a missing
 *  disk, and of one whose drive the Disks panel doesn't list. */
#define PRVSLY_NOTICE_NO_DRIVE (-1)

/** @brief A notification over the picture, as the machine asks for one
 *         (`prvsly_front_notify()`). C has no defaults: whoever asks fills
 *         in every field. */
struct prvsly_notification {
	/** What it tells of. */
	enum prvsly_notice notice;
	/** With `PRVSLY_NOTICE_MISSING_DISK`, the drive whose image is not on
	    the card, by its row in the Disks panel's list, from `0`: the SCSI
	    targets, then the optical drives, then the floppy drive
	    (`next::kDrives` in `core/next/next_choices.hpp`);
	    `PRVSLY_NOTICE_NO_DRIVE` for any other notice, and for a drive the
	    list hasn't. */
	int drive;
	/** What it fills in, never `NULL`: the admin's address, as
	    `"http://10.0.0.159/"`; the disk image's path, whose name it shows;
	    or Previous's notice. Valid while the call runs. */
	const char *subject;
	/** With `PRVSLY_NOTICE_ADMIN`, the code the admin is claimed with while
	    it has no password, as `"12345678"` (`prvsly_admin_claim_code()` in
	    `host/networking.h`), which the notification shows on a line of its
	    own; `""` once the admin has a password, which leaves that line out,
	    and for any other notice. `NULL` counts as `""`. Valid while the call
	    runs. */
	const char *code;
	/** The whole line `src/port/osd.c`'s on-screen display shows, never
	    `NULL`, valid while the call runs. Deprecated: it goes with
	    `osd.c` in P120, and the notification's words are its own. */
	const char *line;
};

/** @brief Rows of the picture, from the top. */
struct prvsly_rows {
	/** The first, from `0`. */
	int first;
	/** How many, from it down; `0` or less are none. */
	int count;
};

/**
 * @brief Shows a notification over the picture for 3 s.
 *
 * The admin's address and claim code, Previous's notices and a missing disk
 * image are shown so. A test kernel draws them as the mockup has them,
 * stacked at the picture's top right, a later one of the same kind and
 * headline rewriting the one shown (`interface/f12/notification_front.h`),
 * the admin's claimed one rewriting its unclaimed one; the others show
 * `line` along the picture's bottom, a later line replacing it
 * (`osd_notify` in `src/port/osd.c`), until P120.
 *
 * @param notification What it tells of, valid while the call runs.
 */
void prvsly_front_notify(const struct prvsly_notification *notification);

/**
 * @brief Draws the notifications `prvsly_front_notify()` shows into the
 *        NeXT's picture, once a frame.
 * @param pixels The frame buffer, RGB565.
 * @param pitch Its pixels from line to line.
 * @param width The picture's width.
 * @param height Its height.
 * @return `1` if it drew over the picture, or just stopped doing so, and
 *         the front end then has the rows they cover copied again
 *         (`prvsly_front_notification_rows()`); `0` if not, with nothing
 *         shown, and where the picture is too small for it.
 */
int prvsly_front_draw_notification(uint16_t *pixels, int pitch, int width, int height);

/**
 * @brief The rows of the picture the notifications covered as they were
 *        last drawn, and before, which the front end has copied anew.
 * @param height The picture's height.
 * @return In a test kernel the rows from the stack's top to the foot of its
 *         last notification's shadow, now or a frame before, whichever
 *         reaches lower; otherwise the `28` lines at the picture's bottom
 *         (`OSD_OVERLAY_LINES` in `src/port/osd.h`).
 */
struct prvsly_rows prvsly_front_notification_rows(int height);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_EMULATOR_PREVIOUS_MACHINE_FRONT_CALLS_H_ */
