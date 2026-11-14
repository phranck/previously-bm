/**
 * @file timer.h
 * @brief A controllable clock for framebuffer host tests.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_TESTS_CIRCLE_STUBS_TIMER_H_
#define PRVSLY_TESTS_CIRCLE_STUBS_TIMER_H_

#include <circle/types.h>

/// Clock ticks per second, matching Circle's 1 MHz counter.
#define CLOCKHZ 1000000

/** @brief A clock advanced explicitly by a test and by scheduler yields. */
class CTimer {
public:
  /**
   * @brief Sets the current tick count.
   * @param ticks The new tick count.
   */
  static void SetTicks(u64 ticks) { s_nTicks = ticks; }

  /**
   * @brief Advances the current tick count.
   * @param ticks The ticks to add.
   */
  static void AdvanceTicks(u64 ticks) { s_nTicks += ticks; }

  /**
   * @brief Reads the current tick count.
   * @return Ticks set by the test.
   */
  static u64 GetClockTicks64() { return s_nTicks; }

private:
  inline static u64 s_nTicks = 0;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): state of the host double
};

#endif  // PRVSLY_TESTS_CIRCLE_STUBS_TIMER_H_
