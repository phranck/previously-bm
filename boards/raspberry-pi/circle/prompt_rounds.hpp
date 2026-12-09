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
 * the driver gives a turn at each of its locks and polls, and no interrupt
 * ends the wait that follows, so the loop also goes on at once after a round in
 * which the driver gave such a turn (`CBcm4343Device::GetBusyYields()` in
 * `Kernel::Run()`). Core 0 does not wait while a request arrives at
 * the admin or the next piece of an answer waits, and for
 * `kPromptRoundsMicroseconds` after the last such step, so the acknowledgements
 * and the next request that follow it are taken at once. A Pi without such
 * traffic waits for its interrupts and leaves core 0 asleep: a web admin left
 * open, whose streams send small events and whose page asks every few
 * seconds, keeps core 0 busy a few per cent of the time. A task that waits for
 * the network on its own, the clock's for DNS and NTP, holds the rounds
 * meanwhile (`PromptRoundsHold`), and a task that yields between the pieces of
 * a long job holds them for its turn (`YieldHoldingRounds()`).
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
inline std::atomic<std::uint64_t> g_LastTraffic{0};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the kernel's loop and the admin's task share it, and nothing else can pass it between them

/**
 * @brief How many `PromptRoundsHold`s are alive; `0` by default.
 *
 * Changed by the tasks that hold and read by the kernel's loop, all on core 0.
 */
inline std::atomic<unsigned> g_Holds{0};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the kernel's loop and every task that holds share it, and nothing else can pass it between them

/**
 * @brief Keeps core 0's loop going without its wait for an interrupt for as long as it lives.
 *
 * A task that waits for the network's answer on its own, such as the clock's
 * for DNS and NTP, holds the rounds while it waits: the answer crosses the
 * same tasks as the admin's frames, and one that is late fails the whole
 * attempt, which the clock repeats only after minutes.
 */
class PromptRoundsHold {
public:
  /** @brief Holds the rounds from now. */
  PromptRoundsHold() { g_Holds.fetch_add(1, std::memory_order_relaxed); }
  PromptRoundsHold(const PromptRoundsHold &) = delete;
  PromptRoundsHold &operator=(const PromptRoundsHold &) = delete;
  PromptRoundsHold(PromptRoundsHold &&) = delete;
  PromptRoundsHold &operator=(PromptRoundsHold &&) = delete;
  /** @brief Lets the rounds go. */
  ~PromptRoundsHold() { g_Holds.fetch_sub(1, std::memory_order_relaxed); }
};

/**
 * @brief Gives the other tasks a turn and holds core 0's rounds meanwhile, so the task that yields gets its next turn in the same round of the kernel's loop.
 *
 * A task that yields between pieces of a long job, and has the next piece
 * ready, would otherwise wait for core 0's next interrupt after each turn, up
 * to the timer's 10 ms. The unpacking of a fetched system yields after each
 * card write of 64 KiB, about 7 ms on next5, and lost 137 of its 368 s to
 * those waits (#794).
 *
 * @param yield The turn itself, `CScheduler::Yield()` on the Pi; not null.
 */
inline void YieldHoldingRounds(void (*yield)()) {
  const PromptRoundsHold hold;
  yield();
}

/**
 * @brief Notes that a request arrived at the admin, or a piece of an answer waits, just now.
 * @param now The system clock in microseconds (`ClockNowCount()`).
 */
inline void NoteTraffic(std::uint64_t now) { g_LastTraffic.store(now, std::memory_order_relaxed); }

/**
 * @brief Whether core 0's loop is to go on with the next round without waiting for an interrupt.
 * @param now The system clock in microseconds (`ClockNowCount()`).
 * @return `true` while a `PromptRoundsHold` lives, or the last noted traffic is less than `kPromptRoundsMicroseconds` ago; `false` otherwise, and before the first.
 */
[[nodiscard]] inline bool PromptRoundsWanted(std::uint64_t now) {
  const std::uint64_t last = g_LastTraffic.load(std::memory_order_relaxed);
  return g_Holds.load(std::memory_order_relaxed) != 0 || (last != 0 && now - last < kPromptRoundsMicroseconds);
}

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_PROMPT_ROUNDS_HPP_
