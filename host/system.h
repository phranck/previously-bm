/**
 * @file system.h
 * @brief The machine itself: how its ARM runs, background work, and
 *        switching it off or restarting it.
 *
 * Everything here is called on core 1.
 *
 * This header is C, for the emulator's C as much as the kernel's C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_HOST_SYSTEM_H_
#define PRVSLY_HOST_SYSTEM_H_

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief The ARM's clock and the chip's temperature, as the board took them
 *        last.
 *
 * The front end logs both every 10 s, the clock followed by `" MHz "` and
 * the temperature followed by `" C"` (`ReportSpeed` in
 * `emulator/previous/machine/front_end.cpp`). On the Pi core 3 asks the
 * firmware for them every `f12::kLiveReadingSeconds` while the emulator runs
 * (`admin::CachedBoard` in `interface/admin-board/cached_board.hpp`), so this
 * call never waits for the firmware.
 *
 * @param mhz Where the clock goes, in whole MHz, as the firmware gave it to
 *        Circle's CPU throttle (`CCPUThrottle::GetClockRate()`); `0` before
 *        core 3's first reading, where the firmware doesn't answer, without
 *        the throttle, and always in the desktop simulator.
 * @param celsius Where the temperature goes, in whole degrees Celsius,
 *        rounded half up; `0` before core 3's first reading, where the
 *        firmware doesn't answer, and always in the desktop simulator.
 */
void prvsly_cpu_status(unsigned *mhz, unsigned *celsius);

/**
 * @brief The ARM's highest clock since the Pi started, which decides how many
 *        of the NeXT's clocks the Control Board offers (`next::CpuClocksFor()` in
 *        `core/next/next_choices.hpp`).
 *
 * The firmware fixes it as the Pi starts, a Pi 4's by `config.txt`'s boost
 * line (`prvsly_arm_boost()`), so it stays the same until the next start.
 *
 * @return On the Pi the highest clock Circle's CPU throttle read from the
 *         firmware as it started (`CCPUThrottle::GetMaxClockRate()`), in whole
 *         MHz: `1500` or `1800` on a Pi 4, `2400` on a Pi 5 and a Pi 500;
 *         `0` without the throttle. `PRVSLY_DESKTOP_ARM_MEGAHERTZ` in the
 *         desktop simulator.
 */
unsigned prvsly_arm_megahertz_max(void);

/** @brief What `prvsly_arm_megahertz_max()` answers in the desktop simulator:
 *         `2400`, a Pi 5's, as a Mac keeps up with every clock the menu offers. */
#define PRVSLY_DESKTOP_ARM_MEGAHERTZ 2400U

/**
 * @brief Gives the F12 live readings their once-a-second turn.
 *
 * The board's host entry point calls `f12::UpdateLiveReadings()` with the
 * current clock. The readings themselves rate-limit this to their interval
 * (`f12::kLiveReadingSeconds`) and keep the load and per-core histories while
 * the menu is closed. On the Pi they read what core 3 took last of the
 * firmware and the card (`admin::CachedBoard`), so this call never waits for
 * either.
 */
void prvsly_live_readings_tick(void);

/**
 * @brief The machine's name, for people.
 *
 * The Control Board's Info panel shows it as the board (`interface/f12/front/menu_front.cpp`).
 *
 * @return On the Pi the name Circle reads from the firmware, such as
 *         `"Raspberry Pi 5 Model B"` (`CMachineInfo::GetMachineName`), with
 *         the Compute Modules named `"Raspberry Pi CM4"` and the like
 *         (`prvsly::ShownBoardName()` in
 *         `boards/raspberry-pi/kernel/shown_board_name.hpp`), or `"Raspberry Pi"` where it
 *         has none; `"Desktop simulator"` in the
 *         desktop simulator. Valid as long as the machine runs.
 */
const char *prvsly_board_name(void);

/** @brief The boards the Control Board's Info panel has a drawing of (`prvsly_which_board()`). */
enum prvsly_board {
	/** `0`: any other board, and the desktop simulator. The Info panel shows
	    the Pi 5's drawing for it, as the web UI does for a board it has no
	    drawing of (`interface/f12/menu_picture.cpp`). */
	PRVSLY_BOARD_OTHER = 0,
	/** `1`: a Raspberry Pi 4 Model B. */
	PRVSLY_BOARD_PI4 = 1,
	/** `2`: a Raspberry Pi 5 Model B. */
	PRVSLY_BOARD_PI5 = 2,
	/** `3`: a Compute Module 4. */
	PRVSLY_BOARD_CM4 = 3,
	/** `4`: a Compute Module 5. */
	PRVSLY_BOARD_CM5 = 4
};

/**
 * @brief Which board the machine is, for the drawing of it the Control Board's
 *        Info panel shows.
 *
 * The four boards are those the web UI has drawings of
 * (`admin/web/parts/board-*.svg`).
 *
 * @return On the Pi the board Circle reads from the firmware
 *         (`CMachineInfo::GetMachineModel`): `PRVSLY_BOARD_PI4`,
 *         `PRVSLY_BOARD_PI5`, `PRVSLY_BOARD_CM4` or `PRVSLY_BOARD_CM5`, and
 *         `PRVSLY_BOARD_OTHER` for any other, a Pi 400 or a Pi 500 among
 *         them; `PRVSLY_BOARD_OTHER` in the desktop simulator.
 */
enum prvsly_board prvsly_which_board(void);

/**
 * @brief Whether the board has a fan connector, which the kernel drives by
 *        the SoC's temperature and the `fan`, `fan_target`, `fan_on_temp`
 *        and `fan_off_temp` settings (`core/settings/settings.h`).
 *
 * The Control Board shows its Cooling panel only where this is so. Both boards
 * wire the connector to GPIO `45`, RP1's PWM1, as Raspberry Pi's Linux
 * describes them (`bcm2712-rpi-5-b.dts`, `bcm2712-rpi-cm5.dtsi`).
 *
 * @return On the Pi `1` for a Raspberry Pi 5 Model B and a Compute Module 5
 *         (`prvsly_which_board()`'s `PRVSLY_BOARD_PI5` and
 *         `PRVSLY_BOARD_CM5`), `0` for every other board, the Pi 4, the Pi
 *         400 and the Pi 500 among them; `0` in the desktop simulator.
 */
int prvsly_fan_connector(void);

/** @brief Whether the ARM runs at 1800 MHz from the next start (`prvsly_arm_boost()`). */
enum prvsly_arm_boost_state {
	/** `0`: the board cannot boost, or its `config.txt` has no boost line
	    to turn, so the Control Board's Machine panel shows no switch for it. */
	PRVSLY_ARM_BOOST_NONE = 0,
	/** `1`: `config.txt` says `arm_boost=0`, so the ARM keeps 1500 MHz. */
	PRVSLY_ARM_BOOST_OFF = 1,
	/** `2`: `config.txt` says `arm_boost=1`, so the ARM runs at 1800 MHz. */
	PRVSLY_ARM_BOOST_ON = 2
};

/**
 * @brief What the card's `config.txt` says of the ARM's boost to 1800 MHz.
 *
 * Only a Pi 4 B of revision 1.4 or later and a Pi 400 boost
 * (`prvsly::admin::BoardCanBoost()` in `interface/admin-kernel/arm_boost.hpp`).
 * The firmware reads `config.txt` at a start, so the answer is what the next
 * start does; Info's ARM reading shows the clock it runs at now.
 *
 * @return On the Pi `PRVSLY_ARM_BOOST_ON` or `PRVSLY_ARM_BOOST_OFF` as the
 *         boost line in `config.txt`'s `[pi4]` section says, and
 *         `PRVSLY_ARM_BOOST_NONE` for a board that cannot boost, a
 *         `config.txt` without the line, and one that cannot be read;
 *         `PRVSLY_ARM_BOOST_NONE` in the desktop simulator.
 */
enum prvsly_arm_boost_state prvsly_arm_boost(void);

/**
 * @brief Turns `config.txt`'s boost line on or off in place, for the next start.
 * @param on Nonzero for `arm_boost=1`, `0` for `arm_boost=0`.
 * @return `1` once the line reads the form asked for, also if it did before;
 *         `0` for a board that cannot boost, and if `config.txt` cannot be
 *         read, has no boost line, or the card refused the write (the log
 *         says so); always `0` in the desktop simulator.
 */
int prvsly_arm_boost_set(int on);

/**
 * @brief Runs a function in the background, for work that waits on the
 *        network, which the emulator must not wait for.
 *
 * On the Pi the function runs as a Circle task on core 0, the scheduler's
 * owner. Core 1 hands its creation to that owner and continues after the
 * handoff. Circle's scheduler deletes the task when the function
 * returns. In the desktop simulator it runs on a thread of its own
 * (`RunInBackground` in `boards/desktop/network/host_network.cpp`). The
 * emulator's socket table connects the NeXT's TCP sockets this way
 * (`RunConnect` in `emulator/previous/sockets/socket_table.cpp`).
 *
 * @param fn The function, not `NULL`; it runs once.
 * @param arg What it gets, any pointer, which has to stay valid until @p fn
 *        is done with it.
 * @return `1` once the function is started, which is always so on the Pi;
 *         `0` if it can't be, as when the desktop simulator gets no thread.
 *         The socket table then fails the NeXT's connect with
 *         `ENETUNREACH`.
 */
int prvsly_run_in_background(void (*fn)(void *arg), void *arg);

/**
 * @brief Writes the log out and restarts the machine; doesn't return.
 *
 * The emulator calls it once it has written the NeXT's files out, for a
 * restart the menu or the web UI asked for (`Power` in
 * `emulator/previous/machine/requests.cpp`). The Pi logs `"Rebooting"`,
 * closes the log file and restarts (`Kernel::Reboot`). The desktop
 * simulator reports `"[sim] reboot requested at frame "` and the frame to
 * the standard error and ends with the exit status `0`.
 */
void prvsly_reboot(void);

/**
 * @brief Writes the log out and switches the machine off, or halts it.
 *
 * The emulator calls it once it has written the NeXT's files out, for the
 * keyboard's power key, the Pi 5's power button, the menu or the web UI
 * (`Power` in `emulator/previous/machine/requests.cpp`). The Pi logs
 * `"Powering off"`, closes the log file, blanks the screen and halts
 * (`Kernel::PowerOff`): the Pi 4 B then waits for GPIO3, the Pi 400 switches
 * off, and the Pi 5, 500 and 500+ wait for their power button or key. The
 * desktop simulator reports `"[sim] power off requested at frame "` and the
 * frame to the standard error and ends with the exit status `0`.
 */
void prvsly_power_off(void);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_HOST_SYSTEM_H_ */
