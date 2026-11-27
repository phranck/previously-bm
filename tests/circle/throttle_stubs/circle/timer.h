//
// timer.h
//
// Stands in for Circle's `CTimer` in the CPU throttle test,
// `tests/circle/cputhrottle_fan_pin_test.cpp`. `CCPUThrottle::Update()` acts
// only when `GetClockTicks()` has moved by 4 seconds since its last action
// (`lib/cputhrottle.cpp`), so the test moves the clock by hand.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_TESTS_CIRCLE_THROTTLE_STUBS_TIMER_H_
#define PRVSLY_TESTS_CIRCLE_THROTTLE_STUBS_TIMER_H_

/// @brief Clock ticks per second, as Circle's `timer.h` defines it:
/// `1000000`, one tick a microsecond.
#define CLOCKHZ 1000000

/// @brief Circle's timer, reduced to the clock the CPU throttle reads, which
/// the test sets.
class CTimer {
 public:
  /// @brief Reads the clock.
  /// @return The ticks the test set last with `SetClockTicks()`; `0` until
  /// then.
  static unsigned GetClockTicks() { return Ticks(); }

  /// @brief Waits, in Circle; here returns at once and leaves the clock
  /// where it is, because the throttle's waits between two clock changes
  /// change nothing the test checks.
  /// @param nMicroSeconds How long Circle would wait; unused.
  static void SimpleusDelay([[maybe_unused]] unsigned nMicroSeconds) {}

  /// @brief Sets the clock.
  /// @param ticks The ticks `GetClockTicks()` returns from now on.
  static void SetClockTicks(unsigned ticks) { Ticks() = ticks; }

 private:
  /// @brief The clock, shared by every caller.
  /// @return The ticks, `0` at the program's start.
  static unsigned &Ticks() {
    static unsigned ticks = 0;
    return ticks;
  }
};

#endif  // PRVSLY_TESTS_CIRCLE_THROTTLE_STUBS_TIMER_H_
