/**
 * @file clock.h
 * @brief The time since start, and waiting.
 *
 * On the Pi, core 1 runs the emulator and, whenever it waits, Circle's
 * tasks, such as the network and the web UI. So the emulator waits through
 * `prvsly_sleep_us()`, never in a loop of its own, and gives the rest of the
 * machine its turn once a frame through `prvsly_picture_show()`
 * (`host/picture.h`).
 *
 * This header is C, for the emulator's C as much as the kernel's C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_HOST_CLOCK_H_
#define PRVSLY_HOST_CLOCK_H_

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief The time since the machine started.
 *
 * Previous takes it as its microsecond counter, by which it keeps the NeXT
 * to real time (`host_get_counter` in
 * `emulator/previous/host/host_calls.cpp`). The front end paces the NeXT's
 * frames and measures the display's refresh rate by it
 * (`emulator/previous/machine/front_end.cpp`), and the profile times the
 * emulator's parts with it.
 *
 * @return Seconds, from `0` up, never going back. On the Pi it is Circle's
 *         system timer since boot, which counts microseconds (`ClockNow()`
 *         in `boards/raspberry-pi/circle/clock.hpp`). In the desktop
 *         simulator it is the simulated time (`SimClock` in
 *         `boards/desktop/clock/sim_clock.hpp`), which moves only when the
 *         emulator waits, gives its turn away or shows a picture, and in the
 *         live mode the host's time since the simulator started.
 */
double prvsly_time(void);

/**
 * @brief Waits, letting Circle's tasks run meanwhile and telling core 0's
 *        watch that core 1 is alive.
 *
 * On the Pi it waits in steps of at most 1 ms (`kSleepStep` in
 * `boards/raspberry-pi/kernel/host_entry.cpp`). Each step tells core 0's
 * watch `Sleeping` (`Core1Stage` in `core/watch/core1_watch.hpp`), so a long
 * wait is no stall. Then Circle's tasks run, up to 1024 bytes of the log's
 * waiting lines go to the log file (`LogDevice::Drain`), and the rest of the
 * step passes with nothing else running. The wait lasts at least @p us, and
 * longer while a task takes long. In the desktop simulator
 * it moves the simulated clock on by @p us, or sleeps that long on the
 * host's clock in the live mode, and then runs what is due: the script's
 * lines, the typed text's keys, or the live page (`Simulator::Sleep`).
 *
 * @param us How long, in microseconds: any value up to the largest
 *        `unsigned`. On the Pi `0` still runs one step. Previous's sleeps
 *        come in parts of at most 1 s (`kLongestSleepPartUs` in
 *        `emulator/previous/host/host_calls.cpp`), the front end waits 1 s
 *        at a time for ever without a display (`kNoDisplaySleepUs` in
 *        `emulator/previous/machine/front_end.cpp`), the test tone waits
 *        1 ms for room in the sound output (`kToneWaitUs` in
 *        `emulator/previous/sound/sound_calls.cpp`), and the Pi's Wi-Fi scan
 *        waits 100 ms between its looks (`ScanWifi` in
 *        `boards/raspberry-pi/network/link.cpp`).
 */
void prvsly_sleep_us(unsigned us);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_HOST_CLOCK_H_ */
