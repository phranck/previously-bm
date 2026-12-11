/**
 * @file front_calls.h
 * @brief What the NeXT's machine asks of its front end: the menu, the
 *        messages in its place, the boot screen and the notifications over
 *        the picture.
 *
 * The emulator is below the interface, so it calls these and the front end
 * defines them, as the machine defines `host/`'s. Every kernel and the
 * desktop simulator have the same front end: the Control Board
 * (`interface/f12/front/menu_front.cpp`), its messages why the NeXT stopped,
 * that no drive holds the disk it starts from, and how the first start of a
 * card Raspberry Pi Imager wrote fetches its system
 * (`interface/f12/front/message_front.cpp`), the notifications over the
 * picture (`interface/f12/notification_front.cpp`), and the boot screen with the
 * emulated NeXT and the wordmark while the NeXT starts
 * (`interface/boot/boot_front.cpp`).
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
 * @return `1` once shown and answered; `0` without the memory for the
 *         panel's picture, which the log hears. The machine then waits
 *         without it: for a key, which starts the NeXT again, after it
 *         switched itself off or halted, and for a request after Previous
 *         stopped.
 */
int prvsly_front_stopped(enum prvsly_stop stop, const char *why);

/** @brief The disk a NeXT is set to start from that no drive holds, which
 *         says what its message names
 *         (`emulator/previous/machine/start_disk.hpp`). */
enum prvsly_start_disk {
	/** `0`: SCSI Disk, and no SCSI target holds a disk. */
	PRVSLY_START_DISK_SCSI = 0,
	/** `1`: Optical Disk, and no connected optical drive holds a disk. */
	PRVSLY_START_DISK_OPTICAL = 1,
	/** `2`: Floppy Disk, and no connected floppy drive holds a disk. */
	PRVSLY_START_DISK_FLOPPY = 2
};

/** @brief How the message about a missing start disk was answered
 *         (`prvsly_front_no_start_disk()`). */
enum prvsly_start_answer {
	/** `0`: the front end could not show it, without the memory for the
	    message's picture, which the log hears; the NeXT starts as it is
	    set. */
	PRVSLY_START_NO_MESSAGE = 0,
	/** `1`: Start NeXT; the NeXT starts as it is set, without its disk. */
	PRVSLY_START_AS_SET = 1,
	/** `2`: the menu closed, or a request waits; the caller takes the
	    requests up and looks for the disk again. */
	PRVSLY_START_LOOK_AGAIN = 2
};

/**
 * @brief Says that no drive holds the disk the NeXT is set to start from, in
 *        the front end's own panel, until it is answered.
 *
 * The NeXT is reset and its CPU not yet running; the display and the sound
 * keep going. It returns as soon as a request waits
 * (`prvsly_next_pending_requests()`).
 *
 * @param disk The disk no drive holds (`MissingStartDisk()` in
 *        `emulator/previous/machine/start_disk.hpp`).
 * @return How it was answered.
 */
enum prvsly_start_answer prvsly_front_no_start_disk(enum prvsly_start_disk disk);

/**
 * @brief Shows how far a card's first start is in the front end's own panel,
 *        until its system's disk is on the card.
 *
 * The NeXT has not started yet; the display and the sound keep going. The
 * panel follows the fetch (`prvsly_first_start_read()` in
 * `host/first_start.h`): waiting for the network, the fetch and the unpacking
 * with their bar, no network, and a fetch that failed, which Try Again asks
 * the admin to try once more (`prvsly_first_start_retry()`). Power Off
 * Previously asks the Pi to switch off, which the wait takes up at once, and
 * Previously Menu... and F12 open the menu.
 *
 * @return `1` once the first start is over, its disk on the card, or the card
 *         names no system any more; `0` without the memory for the panel's
 *         picture, which the log hears, and then nothing was shown.
 */
int prvsly_front_first_start(void);

/**
 * @brief Draws the boot screen's next frame over the NeXT's picture, once a
 *        frame while the NeXT runs.
 *
 * The boot screen shows from the NeXT's first frame on, the NeXT running on
 * behind it, until its time is up; afterwards it does nothing.
 *
 * @param mode_changed When the display last changed its mode, in seconds
 *        (`prvsly_time()`), as `prvsly_display_match_rate()` said; `0` if it
 *        never did. A screen shows nothing for a while after a change, and
 *        the boot screen waits for it.
 */
void prvsly_front_boot_frame(double mode_changed);

/**
 * @brief Whether the boot screen stands over the NeXT's picture now.
 *
 * While it does, the picture is not on screen, so the notifications over it
 * do not run their seconds (`prvsly_front_draw_notification()`).
 *
 * @return `1` while it stands; `0` before its time starts, afterwards and with
 *         `boot_screen` off.
 */
int prvsly_front_boot_showing(void);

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
};

/** @brief Rows of the picture, from the top. */
struct prvsly_rows {
	/** The first, from `0`. */
	int first;
	/** How many, from it down; `0` or less are none. */
	int count;
};

/**
 * @brief Shows a notification over the picture for 3 s, or 10 s for the admin's
 *        (`kAdminNotificationSeconds` in `interface/f12/notifications.hpp`).
 *
 * The admin's address and claim code, Previous's notices and a missing disk
 * image are shown so, as the mockup has them: stacked at the picture's top
 * right, a later one of the same kind and headline rewriting the one shown,
 * the admin's claimed one rewriting its unclaimed one.
 *
 * @param notification What it tells of, valid while the call runs; `NULL`
 *        shows nothing.
 */
void prvsly_front_notify(const struct prvsly_notification *notification);

/**
 * @brief Draws the notifications `prvsly_front_notify()` shows into the
 *        NeXT's picture, once a frame, and lets those go whose seconds are up.
 * @param pixels The frame buffer, RGB565; `NULL` draws nothing.
 * @param pitch Its pixels from line to line, at least @p width.
 * @param width The picture's width, from `1` up.
 * @param height Its height, from `1` up.
 * @return `1` if it drew over the picture, or the last one just went, and
 *         the front end then has the rows they cover copied again
 *         (`prvsly_front_notification_rows()`); `0` with nothing shown now
 *         or a frame before, and for a frame buffer it can't draw into.
 */
int prvsly_front_draw_notification(uint16_t *pixels, int pitch, int width, int height);

/**
 * @brief The rows of the picture the notifications covered as they were
 *        last drawn, and before, which the front end has copied anew.
 * @param height The picture's height; no row past it is given.
 * @return The rows from the stack's top to the foot of its last
 *         notification's shadow, now or a frame before, whichever reaches
 *         lower; none before anything was drawn.
 */
struct prvsly_rows prvsly_front_notification_rows(int height);

/**
 * @brief Draws the notice that the NeXT has one display into the second
 *        display's picture: black, with two white lines in its middle,
 *        across and down, "This NeXT has one display." over "Please use the
 *        other HDMI port." (`kNoticeLines` in `interface/f12/second_notice.cpp`).
 *
 * A Pi 5 shows that picture on the HDMI port whose display doesn't show the
 * NeXT's (`emulator/previous/machine/second_picture.hpp`).
 *
 * @param pixels The picture, RGB565; `NULL` draws nothing.
 * @param pitch Its pixels from line to line, at least @p width; a smaller
 *        one draws nothing.
 * @param width Its width, from `1` up; less draws nothing.
 * @param height Its height, from `1` up; less draws nothing.
 */
void prvsly_front_draw_second_notice(uint16_t *pixels, int pitch, int width, int height);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_EMULATOR_PREVIOUS_MACHINE_FRONT_CALLS_H_ */
