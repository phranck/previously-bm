/**
 * @file next_machine.h
 * @brief The NeXT as a machine: starting and running it, its display's
 *        pace, the requests to restart it or switch the Pi off, and
 *        Previous's settings on the card.
 *
 * The board starts it (`prvsly_next_main()`); the menu, the admin and the
 * Pi's power button ask it things. The emulator's thread runs it. Every
 * request, and `prvsly_next_pending_requests()`, may be called from any core
 * (`emulator/previous/machine/requests.cpp`).
 *
 * This header is C, for the emulator's C as much as its C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_MACHINE_NEXT_MACHINE_H_
#define PRVSLY_EMULATOR_PREVIOUS_MACHINE_NEXT_MACHINE_H_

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
 * `boards/desktop/simulator/previously_sim.cpp`). Without a display it logs
 * `"no display"` and waits for good; once Previous stops it shows why and
 * keeps the display and the sound going.
 */
void prvsly_next_main(void);

/**
 * @brief Takes the folder on the card the NeXT's files are in from the
 *        `root` setting, once, and makes it Previous's home folder, the
 *        environment's `HOME`.
 *
 * The board calls it once its settings are read and before the emulator's
 * thread and the admin start (`Kernel::StartCard()` in
 * `boards/raspberry-pi/kernel/pi_kernel.cpp`, `main()` in
 * `boards/desktop/simulator/previously_sim.cpp`). From then on nothing
 * changes the folder or the environment, so the admin's core and the
 * emulator's read both while the Control Board rewrites the settings.
 */
void prvsly_next_settle_card_root(void);

/**
 * @brief The folder on the card the NeXT's files are in; any core may ask.
 *
 * The NeXT's paths on the card start from it.
 *
 * @return The `root` setting as `prvsly_next_settle_card_root()` took it, up
 *         to `127` characters; its default, `"/"`, before.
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
 * @brief Keeps the sound fed and the files written while a menu waits,
 *        takes up a request to switch the Pi off, and publishes the settings
 *        for the admin where they changed.
 *
 * The Control Board, its messages (`interface/f12/`) and the front end's waits
 * call it on each of their rounds
 * (`emulator/previous/machine/front_end.cpp`). It feeds silence to the sound
 * output, pushes the files out once a second, and with a request for the Pi
 * to restart or switch off, for the NeXTdimension, or for the settings in
 * `previous.cfg`, takes up every request that waits, while the NeXT doesn't
 * run. While it runs, the request waits for the emulator's next
 * tick, which asks the NeXT to switch itself off first, and a menu closes
 * for it (`prvsly_next_pending_requests()`).
 */
void prvsly_next_idle(void);

/**
 * @brief The display's refresh rate, as measured.
 *
 * The front end shows a frame for each refresh, and the Control Board's Info
 * panel shows the rate (`interface/f12/front/menu_front.cpp`).
 *
 * @return Hz: the last plausible measure, from above `20` to below `250`;
 *         `PRVSLY_NEXT_DISPLAY_HZ` until one is made.
 */
double prvsly_next_refresh_rate(void);

/** @brief The picture's settings changed: the frame buffer is cleared and
 *         the picture shown anew, at the `aspect` setting. It runs after
 *         Previous's settings are applied (`prvsly_next_settings_apply()`)
 *         and after the Control Board's Display panel changes the `scale`
 *         setting (`interface/f12/front/menu_front.cpp`). Without a display it
 *         does nothing. */
void prvsly_next_video_settings_changed(void);

/** @brief The display's resolution setting changed: its rate is measured
 *         again, where the board set a new mode, and the sound opened anew.
 *         The Control Board's Display panel calls it after the resolution changed
 *         (`interface/f12/front/menu_front.cpp`). */
void prvsly_next_display_mode_changed(void);

/** `prvsly_next_request_power()`'s restart of the Pi: `0`. */
#define PRVSLY_POWER_RESTART 0
/** `prvsly_next_request_power()`'s switching the Pi off: `1`. */
#define PRVSLY_POWER_OFF 1
/** Neither a restart nor a switching off of the Pi under way
 *  (`prvsly_next_power_under_way()`): `-1`. */
#define PRVSLY_POWER_NONE (-1)

/**
 * @brief Whether the Pi is about to restart or switch off; any core may ask.
 *
 * The admin's status tells it, so the page says the machine is restarting
 * before the Pi stops answering (`EmulatorRun::power` in
 * `interface/admin-emulator/emulator_source.hpp`). A request of
 * `prvsly_next_request_power()` or `prvsly_next_request_restart_at_once()` is
 * under way from the moment it is asked. One of `prvsly_next_press_power()`
 * is under way only once the NeXT is off and the Pi goes down, since the
 * person at the Pi may still cancel NeXTSTEP's Power panel. A switching off
 * that lapses, and a Pi that stays on because the NeXT's files could not be
 * written out, are no longer under way
 * (`emulator/previous/machine/requests.cpp`).
 *
 * @return `PRVSLY_POWER_RESTART` or `PRVSLY_POWER_OFF` while one is under
 *         way; `PRVSLY_POWER_NONE` otherwise, which is the start.
 */
int prvsly_next_power_under_way(void);

/**
 * @brief Asks for the Pi to restart or switch off, once the NeXT's files are
 *        written out; any core may ask.
 *
 * The menu, the admin and the desktop simulator's script ask, each having
 * asked its person already. The next tick, or the next round of a menu's
 * wait, takes the request up; a later request before then replaces an
 * earlier one. While the NeXT runs, its power key is pressed first, the
 * requests answer NeXTSTEP's Power panel with Turn It Off, NeXTSTEP shuts
 * down, and the Pi follows once the NeXT has switched itself off. Switching
 * off is dropped where that takes more than 120 s; a restart keeps waiting
 * (`emulator/previous/machine/requests.cpp`).
 *
 * @param power_off `PRVSLY_POWER_OFF`, or any value but `0`, to switch off;
 *        `PRVSLY_POWER_RESTART` to restart.
 */
void prvsly_next_request_power(int power_off);

/**
 * @brief The keyboard's power key or the Pi 5's power button was pressed:
 *        the Pi is to switch off, as `prvsly_next_request_power()` asks, but
 *        NeXTSTEP's Power panel is left for the person at the Pi, who may
 *        still cancel; any core may call it.
 *
 * The front end calls it for the key (`GuiEvent_EventHandler()` in
 * `emulator/previous/machine/front_end.cpp`), the Pi's kernel for the button
 * (`boards/raspberry-pi/kernel/pi_kernel.cpp`).
 */
void prvsly_next_press_power(void);

/**
 * @brief Asks the emulator to answer NeXTSTEP's Power panel if it is shown.
 *
 * The admin's kiosk asks. The next tick checks the same title as the menu's
 * shutdown request before pressing Return. Another window, or a NeXT that no
 * longer runs, receives no key.
 */
void prvsly_next_request_panel_answer(void);

/**
 * @brief Asks the emulator to press the NeXT's power key, so NeXTSTEP shows
 *        its Power panel to the person at the Pi.
 *
 * The admin's kiosk asks (`interface/admin-emulator/kiosk.hpp`). The next
 * tick presses the key (`prvsly_next_press_power_key()` in
 * `emulator/previous/input/next_input.h`), so only the emulator's thread
 * fills the NeXT's key queue. It waits only while the NeXT runs, and a
 * request that finds the NeXT stopped is dropped.
 */
void prvsly_next_request_power_key(void);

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
 *         that wait. Settings the Control Board held for the NeXT's next start
 *         come with that start's one reset. */
void prvsly_next_request_restart(void);

/**
 * @brief Asks for the NeXT to start with the settings `previous.cfg` holds
 *        now; any core may ask.
 *
 * The admin asks once it has written the machine chosen into the file
 * (`POST /api/machine`). The next tick, or the next round of a wait while the
 * NeXT doesn't run, loads the file and holds what it loaded for the NeXT's
 * next start, as the Control Board holds its settings
 * (`prvsly::machine::HoldFileSettings()`). While the NeXT runs, its power key
 * is pressed, NeXTSTEP's Power panel is answered with Turn It Off, and the
 * NeXT starts with them once it has switched itself off, as the Control Board's
 * settings start it (`prvsly::machine::RequestSettingsStart()`). While it
 * doesn't run, the Pi restarts, and the kernel starts Previous with the file.
 * The log hears `"the NeXT is to start with previous.cfg as it stands"`.
 */
void prvsly_next_request_file_settings(void);

/**
 * @brief Asks for the NeXT to start again from a disk image, as its first
 *        SCSI hard disk; one at a time.
 *
 * The admin's `/api/test/start-from-disk` and the desktop simulator's script
 * ask. The next tick takes it up the way the Control Board does it with its Disks
 * panel, Start From SCSI Disk and Restart NeXT
 * (`prvsly::machine::CloseWithSettings()`): Previous's first SCSI target is
 * the image, the NeXT boots from SCSI, and it starts again at once in one
 * reset, without NeXTSTEP shutting down.
 *
 * @param path The image's path on the card, up to `next::kCardPathBytes` less
 *        one characters; a longer one is logged and dropped as the tick takes
 *        it up. `NULL`, or a request while one waits, is dropped.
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
 * @brief Asks for one of the NeXT's SCSI drives to be set as the Control Board's
 *        Disks panel sets it; one at a time.
 *
 * The admin asks (`boards/raspberry-pi/admin-disks`, `/api/test/drive`): the
 * disk the machine boots, a disc put into a drive, a disc taken out. The next
 * tick takes it up through the menu's settings path
 * (`prvsly::machine::CloseWithSettings()`). Previous changes a hard disk or a
 * drive's kind only by starting the NeXT again (`Change_DoNeedReset` in its
 * `change.c`), so a NeXT that runs is then asked to switch itself off,
 * NeXTSTEP shuts down, and the NeXT starts again with the drive. A disc
 * changed in a drive that is a CD-ROM already goes into the running NeXT at
 * once. The log hears `"the NeXT's SCSI drive "`, the drive and `" is set"`.
 *
 * @param slot The drive, from `0` to `6`; a higher one is dropped.
 * @param device `PRVSLY_DRIVE_NONE`, `PRVSLY_DRIVE_HARD_DISK` or
 *        `PRVSLY_DRIVE_CD_ROM`; another value is dropped.
 * @param path The image's path on the card, up to `next::kCardPathBytes` less
 *        one characters; a longer one is logged and dropped as the tick takes
 *        it up. `NULL` or `""` leaves the drive with no disk.
 * @param write_protected `1` to write protect the disk, `0` not to,
 *        `PRVSLY_DRIVE_KEEP_PROTECTION` to leave it as it is.
 * @return `1` once it is asked; `0` while an earlier one waits, and for a
 *         request that is dropped.
 */
int prvsly_next_request_drive(unsigned slot, int device, const char *path, int write_protected);

/**
 * @brief Asks to connect or disconnect an optical or floppy drive for the NeXT's next start.
 *
 * The admin asks (`/api/test/drive-connection`). The next tick writes the connection through the Control Board's settings path. A changed connection restarts the NeXT after NeXTSTEP has shut down. While the drive is being disconnected, its disk is ejected and its protection is cleared.
 *
 * @param slot The drive, from `7` to `9`; other values are dropped.
 * @param connected `1` to connect, `0` to disconnect.
 * @return `1` once it is asked; `0` while an earlier one waits, and for a request that is dropped.
 */
int prvsly_next_request_drive_connection(unsigned slot, int connected);

/**
 * @brief Asks to eject the image from any of the NeXT's drives.
 *
 * The admin asks (`/api/test/drive-eject`). A hard disk is ejected as the NeXT restarts after NeXTSTEP has shut down, while a CD-ROM, an optical disk or a floppy is ejected at once. The image path and write protection are cleared. The drive's connection and a CD-ROM or floppy target's kind are kept.
 *
 * @param slot The drive, from `0` to `9`; a higher one is dropped.
 * @return `1` once it is asked; `0` while an earlier one waits, and for a request that is dropped.
 */
int prvsly_next_request_eject(unsigned slot);

/**
 * @brief Asks to create a blank floppy image and insert it, as the Control Board's New Blank Disk... does.
 *
 * The admin asks (`/api/test/blank-floppy`). The next tick creates the image in the card's `disks` folder without overwriting an existing name and inserts it into the floppy drive. The drive is connected if necessary. With an already connected drive, the image goes in at once. With a disconnected one, the connection and insertion take effect as the NeXT restarts after NeXTSTEP has shut down.
 *
 * @param bytes The image size: `737280`, `1474560` or `2949120`; other values are dropped.
 * @param write_protected `1` to protect the inserted image, `0` to leave it writable; other values are dropped.
 * @return `1` once it is asked; `0` while an earlier one waits, and for a request that is dropped.
 */
int prvsly_next_request_blank_floppy(unsigned bytes, int write_protected);

/** No file placement is asked or answered (`prvsly_next_take_place_outcome()`):
 *  `0`, the start, and what each outcome taken leaves. */
#define PRVSLY_PLACE_NONE 0
/** The placement waits for the emulator: `1`. */
#define PRVSLY_PLACE_WAITS 1
/** The file is in its place: `2`. */
#define PRVSLY_PLACE_DONE 2
/** A drive holds the guarded image, so nothing moved: `3`. */
#define PRVSLY_PLACE_HELD 3
/** The card refused the move: `4`. The place may be empty then, and the
 *  file is where it was. */
#define PRVSLY_PLACE_FAILED 4

/**
 * @brief Asks to put a file in another's place, but only while none of the
 *        NeXT's drives holds an image.
 *
 * The admin asks for the last step of a disk's copy
 * (`interface/admin-disks/copy_job.hpp`). The next tick, or the next round of
 * a menu or a wait, takes it up on the emulator's thread, which alone changes
 * what the drives hold, so no drive can take the image between the check and
 * the move. The drives checked are those the NeXT runs with and those it
 * starts with next, every SCSI target, optical drive and floppy drive. Where
 * one holds @p guarded, nothing moves and the outcome is
 * `PRVSLY_PLACE_HELD`. Otherwise the file at @p to is removed, as the card
 * renames only onto a free name, @p from takes its path, and the outcome is
 * `PRVSLY_PLACE_DONE`, or `PRVSLY_PLACE_FAILED` where the card refused. The
 * log hears `"a file is not put in place, because a drive holds "` and the
 * image for a held one.
 *
 * @param from The file, as Previous's settings name paths
 *        (`prvsly_next_card_path()`).
 * @param to The path it takes, in the same form.
 * @param guarded The image no drive may hold, in the same form: the disk a
 *        restore writes over, or the disk a backup read.
 * @return `1` once it is asked, and the outcome is `PRVSLY_PLACE_WAITS`;
 *         `0` while an earlier one waits or its outcome is not taken, and for
 *         a null path, which is dropped.
 */
int prvsly_next_request_place(const char *from, const char *to, const char *guarded);

/**
 * @brief The outcome of the placement asked last
 *        (`prvsly_next_request_place()`); any core.
 *
 * A final outcome is taken: the next call answers `PRVSLY_PLACE_NONE`, and
 * the next placement may be asked.
 *
 * @return `PRVSLY_PLACE_NONE` where none is asked, `PRVSLY_PLACE_WAITS` while
 *         it waits, and `PRVSLY_PLACE_DONE`, `PRVSLY_PLACE_HELD` or
 *         `PRVSLY_PLACE_FAILED` once it is taken up.
 */
int prvsly_next_take_place_outcome(void);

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
 * @brief How often the NeXT has started, a start being every cold reset:
 *        the first, each switching on after it switched itself off or
 *        halted, and each restart; the emulator's thread only.
 *
 * The front end looks for the start disk after each new start by it
 * (`emulator/previous/machine/front_end.cpp`). The admin reads the count on
 * its own core with the rest of the run (`prvsly::machine::LatestRun()` in
 * `emulator/previous/machine/state.hpp`).
 *
 * @return The count, from `0` before the first start up.
 */
unsigned prvsly_next_starts(void);

/**
 * @brief Whether a request waits; menus close for one.
 *
 * The Control Board and its messages ask it on each round (`interface/f12/`), and
 * so does the front end's wait for a key.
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
 *         again after a machine change (`ForgetRoms()` in
 *         `emulator/previous/machine/rom_settings.cpp`). */
void prvsly_next_find_roms(void);

/**
 * @brief The RAM Previous holds for the NeXT, as the admin tells it
 *        (`boards/raspberry-pi/admin/pi_board_source.cpp`); any core may ask.
 * @return Its size in whole megabytes, by the machine `32`, `64` or `128`,
 *         without the video memory and the ROM; `0` before Previous allocates
 *         it and after it is freed (`host_ram_allocated()` in
 *         `emulator/previous/host/prefix.h`).
 */
unsigned prvsly_next_ram_megabytes(void);

/**
 * @brief How fast the NeXT runs.
 *
 * The Control Board's Info panel shows it. The log's report every 10 s measures
 * the time since its last report instead, from the counters the admin's
 * structured state gives as well (`SharesBetween()` in
 * `emulator/previous/machine/machine_rules.hpp`).
 *
 * @return In percent of the real machine's speed, over the last two
 *         seconds, rounded to the nearest; `100` before the first measure.
 */
int prvsly_next_speed_percent(void);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_EMULATOR_PREVIOUS_MACHINE_NEXT_MACHINE_H_ */
