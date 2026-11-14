/**
 * @file scheduler.h
 * @brief A scheduler double that advances the test clock on every yield.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_TESTS_CIRCLE_STUBS_SCHEDULER_H_
#define PRVSLY_TESTS_CIRCLE_STUBS_SCHEDULER_H_

#include "circle/timer.h"

/** @brief Counts yields and advances time instead of scheduling tasks. */
class CScheduler {
public:
  /** @brief Counts one yield and advances the clock by one millisecond. */
  void Yield() {
    ++m_nYields;
    CTimer::AdvanceTicks(kYieldTicks);
  }

  /** @brief Resets the yield count. */
  void Reset() { m_nYields = 0; }

  /**
   * @brief Reads the yield count.
   * @return Yields since `Reset()`.
   */
  [[nodiscard]] unsigned Yields() const { return m_nYields; }

  /**
   * @brief Returns the scheduler used by the production call.
   * @return The one host double.
   */
  static CScheduler *Get() {
    static CScheduler scheduler;
    return &scheduler;
  }

private:
  static constexpr u64 kYieldTicks = 1000;  ///< One millisecond of the 1 MHz test clock.

  unsigned m_nYields = 0;  ///< Yields since `Reset()`.
};

#endif  // PRVSLY_TESTS_CIRCLE_STUBS_SCHEDULER_H_
