/**
 * @file spare_core.h
 * @brief A core the emulator may give one function that runs for as long as
 *        it likes, beside the core the emulator itself runs on.
 *
 * The NeXTdimension's i860 runs on it
 * (`emulator/previous/dimension/i860.hpp`), so the m68k keeps its core to
 * itself. On the Pi it is core 2 (`kSpareCore` in
 * `boards/raspberry-pi/circle/pi_cores.hpp`), which takes jobs from the
 * work queue while it has no function. The desktop simulator has none: it
 * takes the same course every time on one thread
 * (`boards/desktop/simulator/simulator.hpp`), and what would run on the core
 * runs on the emulator's thread instead.
 *
 * The core has no scheduler and takes no interrupts, so its function waits
 * with `prvsly_spare_core_wait()` and is woken with
 * `prvsly_spare_core_wake()`, and never sleeps for a time. The emulator's
 * core waits for the function the same way, with
 * `prvsly_emulator_core_wait()`, and the function wakes it with
 * `prvsly_emulator_core_wake()`.
 *
 * This header is C, for the emulator's C as much as the kernel's C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_HOST_SPARE_CORE_H_
#define PRVSLY_HOST_SPARE_CORE_H_

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Whether the machine has a spare core; any core.
 *
 * Previous is told one core more where it has (`host_num_cpus()` in
 * `emulator/previous/host/host_calls.cpp`), and then gives the
 * NeXTdimension's i860 a thread of its own.
 *
 * @return `1` on the Pi; `0` in the desktop simulator.
 */
int prvsly_spare_core_available(void);

/**
 * @brief Gives the spare core a function to run; core 1.
 * @param run The function, not `NULL`; it runs once on the spare core, from
 *        the next time that core looks, and the core is taken until it
 *        returns.
 * @param context What it gets, any pointer, which has to stay valid until
 *        `prvsly_spare_core_join()` has returned.
 * @return `1` once the core has the function; `0` while it still has one,
 *         and always in the desktop simulator.
 */
int prvsly_spare_core_start(void (*run)(void *context), void *context);

/**
 * @brief Waits until the spare core is woken; the spare core, inside its
 *        function.
 *
 * A wake sent before the wait began ends it at once, so a function that
 * tests its condition and then waits misses no wake sent in between. It may
 * also return without a wake, as other events wake the Pi's cores too
 * (`Workers::Post()`), so the function tests its condition again each time.
 * The wait is the core's idle time in the admin's figures.
 */
void prvsly_spare_core_wait(void);

/**
 * @brief Wakes the spare core from `prvsly_spare_core_wait()`, or lets its
 *        next wait return at once; any core.
 */
void prvsly_spare_core_wake(void);

/**
 * @brief Waits until the spare core's function wakes the emulator's core;
 *        core 1, while the function is to catch up with it.
 *
 * A wake sent before the wait began ends it at once, so core 1 says first
 * that it waits, then tests what it waits for, and then waits, and misses no
 * wake sent in between. It may also return without a wake, as the cores'
 * event wakes every core that waits for it (`prvsly_spare_core_wake()`,
 * `Workers::Post()`), so core 1 tests again each time. The wait is core 1's
 * idle time in the admin's figures. It does not beat core 1's watch
 * (`core/watch/core1_watch.hpp`), because it lasts only until the function
 * has made progress: a wait the watch finds too long is a spare core that
 * makes none, and the watch reports it as core 1's stall. The desktop
 * simulator has no spare core, and there it returns at once.
 */
void prvsly_emulator_core_wait(void);

/**
 * @brief Wakes the emulator's core from `prvsly_emulator_core_wait()`, or lets
 *        its next wait return at once; the spare core, inside its function.
 */
void prvsly_emulator_core_wake(void);

/**
 * @brief Waits until the function `prvsly_spare_core_start()` gave the core
 *        has returned; core 1, after it has told the function to return and
 *        woken it. Returns at once while the core has no function.
 */
void prvsly_spare_core_join(void);

/**
 * @brief Whether the caller runs on the spare core; any core.
 *
 * Previous's log asks it, and sends a line from the spare core to the
 * machine's log rather than to the C library's `stderr`, which only core 1
 * may write (`boards/raspberry-pi/posix/previous_log.cpp`).
 *
 * @return `1` on the spare core, in its function or in a job it takes from
 *         the work queue; `0` on every other core, and always in the desktop
 *         simulator.
 */
int prvsly_spare_core_current(void);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_HOST_SPARE_CORE_H_ */
