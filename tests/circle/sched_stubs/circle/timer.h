//
// timer.h
//
// Stands in for Circle's `CTimer` in the scheduler test,
// `tests/circle/scheduler_secondary_core_test.cpp`. The scheduler reads the
// clock to find the tasks whose sleep is over, and delays a secondary core
// with `SimpleusDelay()` (`lib/sched/scheduler.cpp`). The test moves the
// clock by hand, and a delay moves it on by its length at once, so no test
// waits for real time. The clock and the sum of the delays are atomic,
// because the test's threads stand for cores that read them at the same time.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_TESTS_CIRCLE_SCHED_STUBS_TIMER_H_
#define PRVSLY_TESTS_CIRCLE_SCHED_STUBS_TIMER_H_

#include <atomic>

/// @brief The ticks of Circle's clock in a second, as Circle's `timer.h`
/// defines it: `1000000`, so one tick is a microsecond. The scheduler turns a
/// sleep's microseconds into ticks with it.
#define CLOCKHZ 1000000

/// @brief Circle's timer, reduced to a clock the test moves and a record of
/// the delays the scheduler asked for.
class CTimer {
 public:
  /// @brief The one timer.
  /// @return The timer every caller shares, made at the first call.
  static CTimer *Get() {
    static CTimer timer;
    return &timer;
  }

  /// @brief Reads the clock.
  /// @return The ticks since the program's start, each a microsecond: `0`
  /// until `Advance()` or `SimpleusDelay()` moves the clock.
  static unsigned GetClockTicks() { return Ticks().load(); }

  /// @brief Moves the clock on, as time passing does on the board.
  /// @param microSeconds How far, in microseconds, `0` or more.
  static void Advance(unsigned microSeconds) { Ticks() += microSeconds; }

  /// @brief Delays the calling core, as Circle's `SimpleusDelay()` does by
  /// waiting on the clock. Here the clock moves on by the delay at once, and
  /// the delay is added to `Delayed()`.
  /// @param microSeconds How long, in microseconds, `0` or more.
  static void SimpleusDelay(unsigned microSeconds) {
    Advance(microSeconds);
    DelayedMicroSeconds() += microSeconds;
  }

  /// @brief The sum of the delays so far.
  /// @return The microseconds every `SimpleusDelay()` since the program's
  /// start asked for, added up: `0` before the first one.
  static unsigned long long Delayed() { return DelayedMicroSeconds().load(); }

 private:
  /// @brief The clock.
  /// @return A reference to its ticks; `0` at the program's start.
  static std::atomic<unsigned> &Ticks() {
    static std::atomic<unsigned> ticks{0};
    return ticks;
  }

  /// @brief The sum `Delayed()` returns.
  /// @return A reference to it; `0` at the program's start.
  static std::atomic<unsigned long long> &DelayedMicroSeconds() {
    static std::atomic<unsigned long long> delayed{0};
    return delayed;
  }
};

#endif  // PRVSLY_TESTS_CIRCLE_SCHED_STUBS_TIMER_H_
