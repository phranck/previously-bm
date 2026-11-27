/**
 * @file prompt_rounds.hpp
 * @brief Whether core 0's loop goes on with the next round of Circle's tasks at once, or waits for its next interrupt first.
 *
 * Circle's tasks are cooperative and share core 0 with its interrupts. The
 * kernel's loop (`Kernel::Run()`) gives every task one turn (`CScheduler::Yield()`)
 * and then waits for the next interrupt, which is the timer's, 10 ms away
 * (`HZ` in Circle's `include/circle/timer.h`), unless a device interrupts
 * sooner. A frame that crosses the network passes from the Wi-Fi driver's
 * task to the network's tasks to the admin and back, and each hand-over that
 * goes against the order of the tasks needs a round of its own. Over Wi-Fi
 * the driver polls its chip from its own task, no interrupt ends the wait, and
 * an answer's piece took about 110 ms from the client's acknowledgement to the
 * next piece, a ping 340 ms. Core 0 does not wait while a request arrives at
 * the admin or the next piece of an answer waits, and for
 * `kPromptRoundsMicroseconds` after the last such step, so the acknowledgements
 * and the next request that follow it are taken at once. A Pi without such
 * traffic waits for its interrupts and leaves core 0 asleep: a web admin left
 * open, whose streams send small events and whose page asks every few
 * seconds, keeps core 0 busy a few per cent of the time.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_PROMPT_ROUNDS_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_PROMPT_ROUNDS_HPP_

#include <atomic>
#include <cstdint>

namespace prvsly {

/// How long core 0 goes on without waiting after the last step at which a request arrived or a piece of an answer waited, in microseconds of the system clock: `50000`, 50 ms. It is longer than the round trip of an acknowledgement over Wi-Fi, so a body's pieces follow each other inside it, and short enough that the page's polls of a web admin left open keep core 0 asleep most of the time.
inline constexpr std::uint64_t kPromptRoundsMicroseconds = 50000;

/**
 * @brief When a request last arrived at the admin or a piece of an answer last waited, on the system clock in microseconds; `0` before that happened, which is the default.
 *
 * Written by the admin's task and read by the kernel's loop, both on core 0, so
 * a relaxed atomic is enough.
 */
inline std::atomic<std::uint64_t> g_LastTraffic{0};

/**
 * @brief Notes that a request arrived at the admin, or a piece of an answer waits, just now.
 * @param now The system clock in microseconds (`ClockNowCount()`).
 */
inline void NoteTraffic(std::uint64_t now) { g_LastTraffic.store(now, std::memory_order_relaxed); }

/**
 * @brief Whether core 0's loop is to go on with the next round without waiting for an interrupt.
 * @param now The system clock in microseconds (`ClockNowCount()`).
 * @return `true` while the last noted traffic is less than `kPromptRoundsMicroseconds` ago; `false` otherwise, and before the first.
 */
[[nodiscard]] inline bool PromptRoundsWanted(std::uint64_t now) {
  const std::uint64_t last = g_LastTraffic.load(std::memory_order_relaxed);
  return last != 0 && now - last < kPromptRoundsMicroseconds;
}

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_PROMPT_ROUNDS_HPP_
