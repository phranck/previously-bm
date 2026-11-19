/**
 * @file exact_clock_ticks.hpp
 * @brief The exact clock ticks of a count of the CPU's counter, which the counter tests of Circle's timer compare
 *        its conversion with.
 *
 * Circle's timer turns a count of the counter into clock ticks of `CLOCKHZ`. The exact result is
 * `count * CLOCKHZ / frequency`, cut to 64 bits as Circle's `u64` holds it. `ExactClockTicks()` computes the product
 * in 128 bits, so it stays exact where the product leaves 64 bits. `timer_counter_wrap_test.cpp` and
 * `timer_clock_ticks_test.cpp` use it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_TESTS_CIRCLE_EXACT_CLOCK_TICKS_HPP_
#define PRVSLY_TESTS_CIRCLE_EXACT_CLOCK_TICKS_HPP_

#include <circle/timer.h>

#include <cstdint>

namespace prvsly::test {

/// @brief Unsigned 128-bit arithmetic, which holds the product of every 64-bit count with `CLOCKHZ`.
__extension__ using WideCount = unsigned __int128;

/**
 * @brief The exact clock ticks of a count, modulo 2^64.
 * @param count The count of the counter, any value.
 * @param frequency The counts per second of the counter, from `1`.
 * @return `count * CLOCKHZ / frequency`, computed in 128 bits and cut to the low 64.
 */
inline std::uint64_t ExactClockTicks(std::uint64_t count, std::uint64_t frequency) {
  return static_cast<std::uint64_t>(static_cast<WideCount>(count) * CLOCKHZ / frequency);
}

}  // namespace prvsly::test

#endif  // PRVSLY_TESTS_CIRCLE_EXACT_CLOCK_TICKS_HPP_
