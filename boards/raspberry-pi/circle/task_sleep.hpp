/**
 * @file task_sleep.hpp
 * @brief A wait as a Circle task, so the emulator and Circle's other tasks run meanwhile.
 *
 * Whatever waits inside a Circle task, such as the admin, waits here: the
 * display's capture while it waits for a frame (`ScreenCapture::Take()` in
 * `core/screenshot/screen_capture.hpp`), handed in by the admin's routes about
 * the NeXT (`PiEmulator` in
 * `boards/raspberry-pi/admin-emulator/pi_emulator.hpp`) and by the test
 * build's screen (`PiTestMachine` in
 * `boards/raspberry-pi/admin-test/pi_test_machine.hpp`), and the admin's own
 * waits while it stops or restarts the NeXT (`PiEmulator::Wait()`).
 *
 * Source: Circle, `include/circle/sched/scheduler.h`
 * (`CScheduler::MsSleep()`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_TASK_SLEEP_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_TASK_SLEEP_HPP_

#include <circle/sched/scheduler.h>

namespace prvsly {

/**
 * @brief Sleeps as a Circle task: the task waits, and the emulator and Circle's other tasks run until it is woken.
 * @param milliseconds How long, any count from `0` up; there is no default, every caller names it. The capture's wait
 *        for a frame passes `kCapturePollMs`, `10`. `0` returns at once and lets no other task run.
 */
inline void SleepAsATask(unsigned milliseconds) { CScheduler::Get()->MsSleep(milliseconds); }

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_TASK_SLEEP_HPP_
