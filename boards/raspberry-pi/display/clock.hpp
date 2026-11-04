/**
 * @file clock.hpp
 * @brief Waiting in the direct display drivers.
 *
 * Waits for a condition, at most a given time, with or without letting
 * Circle's tasks run, and plain delays. Times are `std::chrono` durations,
 * so a count of milliseconds can't be taken for one of microseconds or of
 * ticks.
 *
 * The time out is measured on the system clock (`ClockNow()` in
 * `boards/raspberry-pi/circle/clock.hpp`).
 *
 * Sources: Circle, `include/circle/timer.h` (`SimpleMsDelay()`);
 * `lib/sched/scheduler.cpp` (`CScheduler::Yield()` runs Circle's tasks on
 * the calling core).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_CLOCK_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_CLOCK_HPP_

#include "boards/raspberry-pi/circle/clock.hpp"

#include <chrono>
#include <circle/sched/scheduler.h>
#include <circle/timer.h>

namespace kms {

/**
 * @brief Waits for a condition, doing something between tries.
 * @param done Says whether the wait is over; asked first, so a condition
 *        already met costs no wait.
 * @param timeout The longest wait, any; the drivers wait from 1 ms to 1 s.
 * @param step Called between tries.
 * @return `true` if @p done became true, `false` on a time out.
 */
template <typename Done, typename Step>
bool WaitUntil(Done done, std::chrono::milliseconds timeout, Step step) {
  const ClockTicks start = ClockNow();
  const auto limit = std::chrono::duration_cast<ClockTicks>(timeout);
  while (!done()) {
    if (ClockNow() - start > limit) {
      return false;
    }
    step();
  }
  return true;
}

/**
 * @brief Waits for a condition, holding the core.
 *
 * The register waits use it (`WaitForSet()` and `WaitForClear()` in
 * `mmio.hpp`), as does `HvsChannel::WaitForChange()`.
 *
 * @param done Says whether the wait is over.
 * @param timeout The longest wait.
 * @return `true` if @p done became true, `false` on a time out.
 */
template <typename Done>
bool WaitUntil(Done done, std::chrono::milliseconds timeout) {
  return WaitUntil(done, timeout, [] {});
}

/**
 * @brief Waits for a condition, running Circle's tasks between tries.
 *
 * The network, Wi-Fi and the web UI only run when the emulator's core
 * yields, so a long wait on that core yields. The double buffering waits
 * for a flip this way (`Frames::WaitForFlip`).
 *
 * @param done Says whether the wait is over.
 * @param timeout The longest wait.
 * @return `true` if @p done became true, `false` on a time out.
 */
template <typename Done>
bool WaitUntilYielding(Done done, std::chrono::milliseconds timeout) {
  return WaitUntil(done, timeout, [] { CScheduler::Get()->Yield(); });
}

/**
 * @brief Holds the core; Circle's tasks don't run meanwhile.
 * @param delay How long, from `0` up; the mode setter waits 1 ms and 20 ms,
 *        the FIFO's recentring 1 ms.
 */
inline void Delay(std::chrono::milliseconds delay) {
  CTimer::SimpleMsDelay(static_cast<unsigned>(delay.count()));
}

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_CLOCK_HPP_
