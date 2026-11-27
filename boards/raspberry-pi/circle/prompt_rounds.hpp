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
 * next piece, a ping 340 ms. While a client is connected the admin asks for
 * the rounds to follow each other without that wait.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_PROMPT_ROUNDS_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_PROMPT_ROUNDS_HPP_

#include <atomic>

namespace prvsly {

/**
 * @brief Where the request for prompt rounds is kept: `true` while core 0's loop must not wait for an interrupt between two rounds, `false` while it may, which is the default.
 *
 * Written by the admin's task and read by the kernel's loop, both on core 0, so
 * a relaxed atomic is enough.
 */
inline std::atomic<bool> g_PromptRounds{false};

/**
 * @brief Sets whether core 0's loop goes on at once (`g_PromptRounds`).
 * @param wanted `true` while a client of the admin is connected, where the rounds of the tasks that carry its frames must not each wait for a tick; `false` otherwise, so an idle Pi waits for its interrupts and leaves core 0 asleep.
 */
inline void WantPromptRounds(bool wanted) { g_PromptRounds.store(wanted, std::memory_order_relaxed); }

/**
 * @brief Whether core 0's loop is to go on with the next round without waiting for an interrupt.
 * @return The last `WantPromptRounds()`; `false` before the first.
 */
[[nodiscard]] inline bool PromptRoundsWanted() { return g_PromptRounds.load(std::memory_order_relaxed); }

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_PROMPT_ROUNDS_HPP_
