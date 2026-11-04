/**
 * @file next_machine.h
 * @brief The NeXT as a machine: starting and running it, its display's
 *        frame buffer and pace, the requests to restart it or switch the
 *        Pi off, and Previous's settings on the card.
 *
 * The board starts it (`prvsly_next_main()`); the menu, the admin and the
 * Pi's power button ask it things. The emulator's thread runs it, and only
 * `prvsly_next_request_power()` is called from another core.
 *
 * This header is C, for the emulator's C as much as its C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_MACHINE_NEXT_MACHINE_H_
#define PRVSLY_EMULATOR_PREVIOUS_MACHINE_NEXT_MACHINE_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The refresh rate the display is asked for, where the machine can set its
 *  mode: `60.0` Hz, as the NeXT's own 68 Hz is unusual for a TV. The front
 *  end asks for it as the emulator starts and after the menu changes the
 *  resolution (`prvsly_display_match_rate` in
 *  `emulator/previous/machine/front_end.cpp`), and takes it as the rate
 *  until one is measured. */
#define PRVSLY_NEXT_DISPLAY_HZ 60.0

/**
 * @brief Opens the display, starts Previous and runs the NeXT; never
 *        returns.
 *
 * The board calls it once, on the emulator's thread
 * (`boards/raspberry-pi/kernel/pi_kernel.cpp`,
 * `boards/desktop/simulator/main.cpp`). Without a display it logs
 * `"no display"` and waits for good; once Previous stops it shows why and
 * keeps the display and the sound going.
 */
void prvsly_next_main(void);

/**
 * @brief The folder on the card the NeXT's files are in.
 *
 * The NeXT's paths on the card start from it, and the menu shows it
 * (`src/port/menu.c`).
 *
 * @return The `root` setting, or its default, `"/"`.
 */
const char *prvsly_next_card_root(void);

/**
 * @brief A path on the card.
 *
 * The ROM search, `previous.cfg` and the menu's `disks` folder are found
 * by it.
 *
 * @param path Where it goes; `""` if it doesn't fit.
 * @param size The bytes @p path holds.
 * @param folder The folder in `prvsly_next_card_root()`; `""` for the root.
 * @param name The file's name; `""` for the folder.
 */
void prvsly_next_card_path(char *path, unsigned size, const char *folder, const char *name);

/**
 * @brief The extensions disk images go by, for the menu's file browser
 *        (`src/port/menu.c`).
 * @return Each extension, small letters without its dot, as
 *         `prvsly::next::kImageTypes` lists them (`core/next/next_images.hpp`),
 *         and a `NULL` after the last.
 */
const char *const *prvsly_next_disk_extensions(void);

/** `prvsly_next_blank_name()`'s and `prvsly_next_make_blank()`'s hard disks:
 *  `0`. */
#define PRVSLY_BLANK_HARD_DISKS 0
/** Their floppies: `1`. */
#define PRVSLY_BLANK_FLOPPIES 1

/** `prvsly_next_make_blank()`'s result: the image is written, `0`. */
#define PRVSLY_BLANK_MADE 0
/** The image could not be made: no file could be opened, or the path doesn't
 *  fit; `1`. */
#define PRVSLY_BLANK_NOT_CREATED 1
/** The card took only part of the image, which is removed again; `2`. */
#define PRVSLY_BLANK_NOT_WRITTEN 2

/**
 * @brief The name of a blank disk New Blank Disk... offers, for the menu
 *        (`src/port/menu.c`).
 * @param floppies `PRVSLY_BLANK_FLOPPIES` for the floppies; any other value
 *        for the hard disks.
 * @param index The disk's place in the list, from `0`.
 * @return Its name, as `"660 MB"`; `NULL` for a place past the last.
 */
const char *prvsly_next_blank_name(int floppies, unsigned index);

/** @brief Told how far a blank disk is written (`prvsly_next_make_blank()`).
 *  @param file The name of the image, as `"blank660-2.sd"`.
 *  @param percent How much is written, from `0` to `100`. */
typedef void (*prvsly_blank_progress)(const char *file, int percent);

/**
 * @brief Writes a blank disk image into the card's `disks` folder, for the
 *        menu (`src/port/menu.c`).
 *
 * A name already taken is not written over: the image goes by the next free
 * one.
 *
 * @param floppies `PRVSLY_BLANK_FLOPPIES` for the floppies; any other value
 *        for the hard disks.
 * @param index The disk's place in the list `prvsly_next_blank_name()` gives.
 * @param path Where the image's path goes with its NUL, as Previous's disk
 *        settings hold it.
 * @param size The bytes @p path holds.
 * @param progress Told how far it is written; `NULL` for none.
 * @return `PRVSLY_BLANK_MADE`, `PRVSLY_BLANK_NOT_CREATED` (also for an
 *         @p index past the last) or `PRVSLY_BLANK_NOT_WRITTEN`.
 */
int prvsly_next_make_blank(int floppies, unsigned index, char *path, unsigned size, prvsly_blank_progress progress);

/**
 * @brief The frame buffer the display shows, for the menu to draw in
 *        (`src/port/osd.c`).
 * @param pitch Where the pixels from one line's start to the next's go; `0`
 *        before the display is open.
 * @return The frame buffer, RGB565; `NULL` before the display is open.
 */
uint16_t *prvsly_next_frame_buffer(int *pitch);

/**
 * @brief Shows the menu's 640x460 area of the frame buffer, or the NeXT's
 *        picture again.
 *
 * The menu's on-screen display asks for its area as it opens and gives it
 * back as it closes (`src/port/osd.c`); the picture comes back whole.
 *
 * @param menu Any value but `0` for the menu's area; `0` for the NeXT's
 *        picture.
 */
void prvsly_next_show_menu_area(int menu);

/**
 * @brief Keeps the sound fed and the files written while a menu waits, and
 *        takes up a request to switch the Pi off.
 *
 * The menu, the on-screen display and the front end's waits call it on
 * each of their rounds (`src/port/menu.c`, `src/port/osd.c`,
 * `emulator/previous/machine/front_end.cpp`). It feeds silence to the sound
 * output, pushes the files out once a second, and with a request for the Pi
 * to restart or switch off takes up every request that waits, while the NeXT
 * doesn't run. While it runs, the request waits for the emulator's next
 * tick, which asks the NeXT to switch itself off first, and a menu closes
 * for it (`prvsly_next_pending_requests()`).
 */
void prvsly_next_idle(void);

/**
 * @brief The display's refresh rate, as measured.
 *
 * The front end shows a frame for each refresh, and the menu shows the
 * rate (`src/port/menu.c`).
 *
 * @return Hz: the last plausible measure, from above `20` to below `250`;
 *         `PRVSLY_NEXT_DISPLAY_HZ` until one is made.
 */
double prvsly_next_refresh_rate(void);

/** @brief The picture's settings changed: the frame buffer is cleared and
 *         the picture shown anew, at the `aspect` setting. It runs after
 *         Previous's settings are applied (`prvsly_next_settings_apply()`)
 *         and after the menu changes the `scale` setting
 *         (`src/port/menu.c`). Without a display it does nothing. */
void prvsly_next_video_settings_changed(void);

/** @brief The display's resolution setting changed: its rate is measured
 *         again, where the board set a new mode, and the sound opened anew.
 *         The menu calls it after the resolution changed
 *         (`src/port/menu.c`). */
void prvsly_next_display_mode_changed(void);

/** `prvsly_next_request_power()`'s restart of the Pi: `0`. */
#define PRVSLY_POWER_RESTART 0
/** `prvsly_next_request_power()`'s switching the Pi off: `1`. */
#define PRVSLY_POWER_OFF 1

/**
 * @brief Asks for the Pi to restart or switch off, once the NeXT's files are
 *        written out; any core may ask.
 *
 * The keyboard's power key, the Pi 5's power button
 * (`boards/raspberry-pi/kernel/pi_kernel.cpp`), the menu, the admin and the
 * desktop simulator's script ask. The next tick, or the next round of a
 * menu's wait, takes the request up; a later request before then replaces
 * an earlier one. While the NeXT runs, its power key is pressed first, the
 * NeXT asks itself and shuts down, and the Pi follows once it has switched
 * itself off; a NeXT that doesn't within 120 s leaves the Pi on
 * (`emulator/previous/machine/requests.cpp`).
 *
 * @param power_off `PRVSLY_POWER_OFF`, or any value but `0`, to switch off;
 *        `PRVSLY_POWER_RESTART` to restart.
 */
void prvsly_next_request_power(int power_off);

/**
 * @brief Asks for the Pi to restart at once, once the NeXT's files are
 *        written out, without asking the NeXT to switch itself off.
 *
 * The admin asks it (`POST /api/pi/reboot`): it is the way out of a NeXT
 * that does not switch itself off. NeXTSTEP is not shut down, so its disks
 * are left as after a power cut. The next tick, or the next round of a
 * menu's wait while the NeXT doesn't run, takes it up; it replaces a
 * request of `prvsly_next_request_power()` that waits, and a later one of
 * those replaces it. The log hears
 * `"the Pi restarts at once, without the NeXT switching itself off"` and
 * then `"the Pi restarts"` (`emulator/previous/machine/requests.cpp`).
 */
void prvsly_next_request_restart_at_once(void);

/** @brief Asks for the NeXT to start again, as switching it off and on
 *         does. The menu, the admin and the desktop simulator's
 *         script ask. While the NeXT runs, the next tick takes it up and
 *         starts it again; a NeXT that waits to be switched on after it
 *         stopped is started once, as a key starts it, when the request ends
 *         that wait. Settings the F12 menu held for the NeXT's next start
 *         come with that start's one reset. */
void prvsly_next_request_restart(void);

/**
 * @brief Asks for the NeXT to start again from a disk image, as its first
 *        SCSI hard disk; one at a time.
 *
 * The desktop simulator's script asks; the next tick takes it
 * up, and then Previous's first SCSI target is the image and the NeXT boots
 * from SCSI.
 *
 * @param path The image's path on the card, kept whole up to the length
 *        Previous's disk settings hold (`kPathBytes` in `requests.cpp`,
 *        `FILENAME_MAX` less its NUL); `NULL`, or a request while one waits,
 *        is dropped.
 */
void prvsly_next_request_start_from(const char *path);

/** `prvsly_next_request_drive()`'s drive of no kind, holding nothing: `0`, Previous's `SD_NONE`. */
#define PRVSLY_DRIVE_NONE 0
/** Its hard disk: `1`, Previous's `SD_HARDDISK`. */
#define PRVSLY_DRIVE_HARD_DISK 1
/** Its CD-ROM: `2`, Previous's `SD_CD`. */
#define PRVSLY_DRIVE_CD_ROM 2
/** Its write protection left as the drive has it: `-1`. `0` takes the protection away and `1` sets it. */
#define PRVSLY_DRIVE_KEEP_PROTECTION (-1)

/**
 * @brief Asks for one of the NeXT's SCSI drives to be set in Previous's
 *        settings and `previous.cfg`; one at a time.
 *
 * The admin asks (`boards/raspberry-pi/admin-disks`): the disk the machine
 * boots, a disc put into a drive, a disc taken out. The next tick takes it
 * up and saves the settings, and nothing is reset: Previous changes a
 * drive's kind or its disk only by resetting the NeXT (`Change_DoNeedReset`
 * in its `change.c`), so the NeXT takes the drive as it is set when it next
 * starts, its SCSI disks opened from the settings again (`SCSI_Reset` in
 * `reset.c`). The log hears `"the NeXT's SCSI drive "`, the drive and
 * `" is set for its next start"`.
 *
 * @param slot The drive, from `0` to `6`; a higher one is dropped.
 * @param device `PRVSLY_DRIVE_NONE`, `PRVSLY_DRIVE_HARD_DISK` or
 *        `PRVSLY_DRIVE_CD_ROM`; another value is dropped.
 * @param path The image's path on the card, kept whole up to the length
 *        Previous's disk settings hold; `NULL` or `""` leaves the drive with
 *        no disk.
 * @param write_protected `1` to write protect the disk, `0` not to,
 *        `PRVSLY_DRIVE_KEEP_PROTECTION` to leave it as it is.
 * @return `1` once it is asked; `0` while an earlier one waits, and for a
 *         request that is dropped.
 */
int prvsly_next_request_drive(unsigned slot, int device, const char *path, int write_protected);

/**
 * @brief Asks for the NeXT to be switched off at once, without asking
 *        NeXTSTEP, as though it had switched itself off.
 *
 * The admin asks it of a NeXT whose screen shows nothing, which NeXTSTEP's
 * power key cannot reach (`interface/admin-emulator/kiosk.hpp`). The next
 * tick takes it up while the NeXT runs; the log hears
 * `"the NeXT is switched off at once, as asked"`, and the NeXT then waits to
 * be switched on again as after it switched itself off. A request that finds
 * the NeXT stopped is dropped.
 */
void prvsly_next_request_switch_off(void);

/**
 * @brief Whether the NeXT runs, switched on, as the admin tells it.
 * @return `1` from its start until it switches itself off, halts or
 *         Previous stops, and again once it starts again; paused by the
 *         menu, it still runs. `0` otherwise.
 */
int prvsly_next_runs(void);

/**
 * @brief Whether Previous runs and can switch the NeXT on, as the admin
 *        tells it.
 * @return `1` once the NeXT has started once, until Previous stops for good;
 *         `0` before and after.
 */
int prvsly_next_previous_runs(void);

/**
 * @brief How often the NeXT has started, a start being every cold reset:
 *        the first, each switching on after it switched itself off or
 *        halted, and each restart.
 * @return The count, from `0` before the first start up. The admin tells by
 *         it a NeXT that somebody switched on again after the admin switched
 *         it off.
 */
unsigned prvsly_next_starts(void);

/**
 * @brief When the NeXT last started.
 * @return Seconds on `prvsly_time()`'s clock (`host/clock.h`); `0.0` before
 *         the first start. The admin gives the NeXT's running time from it.
 */
double prvsly_next_switched_on_at(void);

/**
 * @brief Whether a request waits; menus close for one.
 *
 * The menu and the on-screen display ask it on each round
 * (`src/port/menu.c`, `src/port/osd.c`), and so does the front end's wait
 * for a key.
 *
 * @return `1` if one does, `0` if none.
 */
int prvsly_next_pending_requests(void);

/** @brief Starts the NeXT again, as switching it off and on does
 *         (`Reset_Cold` in Previous's `reset.c`); if its memory can't be had
 *         again, Previous stops. */
void prvsly_next_cold_reset(void);

/** @brief Keeps Previous's settings as they are, before the menu changes
 *         them; `prvsly_next_settings_apply()` compares against them. */
void prvsly_next_settings_begin(void);

/**
 * @brief Puts the menu's changes to Previous's settings into effect, as
 *        Previous's own settings dialog does, and saves them in
 *        `previous.cfg`.
 *
 * Previous works out what the changes need, up to a restart of the NeXT
 * (`Change_CopyChangedParamsToConfiguration` in `change.c`). The picture is
 * then shown anew.
 *
 * @param force_reset Any value but `0` to restart the NeXT even if no
 *        change needs it; `0` to restart it only where a change does.
 */
void prvsly_next_settings_apply(int force_reset);

/** @brief Looks for the machine's ROMs in the card's `roms` folder and its
 *         root where the settings' aren't there, and logs what it found for
 *         each of the three kinds. The emulator calls it as it starts, and
 *         the menu after a machine change (`src/port/menu.c`). */
void prvsly_next_find_roms(void);

/**
 * @brief The RAM Previous holds for the NeXT, as the admin tells it
 *        (`boards/raspberry-pi/admin/pi_board_source.cpp`); any core may ask.
 * @return Its size in whole megabytes, by the machine `32`, `64` or `128`,
 *         without the video memory and the ROM; `0` before Previous allocates
 *         it and after it is freed (`prvsly_next_ram_allocated()` in
 *         `emulator/previous/host/prefix.h`).
 */
unsigned prvsly_next_ram_megabytes(void);

/**
 * @brief How fast the NeXT runs.
 *
 * The log's report every 10 s and the menu show it.
 *
 * @return In percent of the real machine's speed, over the last two
 *         seconds, rounded to the nearest; `100` before the first measure.
 */
int prvsly_next_speed_percent(void);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_EMULATOR_PREVIOUS_MACHINE_NEXT_MACHINE_H_ */
