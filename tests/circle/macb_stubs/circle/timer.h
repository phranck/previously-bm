//
// timer.h
//
// Stands in for Circle's `CTimer` in the Pi 5 Ethernet test,
// `tests/circle/macb_tx_ring_test.cpp`. The driver (`lib/macb.cpp`) reads the
// clock's ticks to time out a frame the controller does not send, and waits
// with `MsDelay()` while it resets the PHY. The clock stands still until the
// test moves it, and a wait takes no time.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_TESTS_CIRCLE_MACB_STUBS_TIMER_H_
#define PRVSLY_TESTS_CIRCLE_MACB_STUBS_TIMER_H_

/// @brief Clock ticks per second, as Circle's `timer.h` defines it:
/// `1000000`, so a tick is a microsecond.
#define CLOCKHZ 1000000

/// @brief Circle's timer, with a clock the test moves.
class CTimer {
 public:
  /// @brief The one timer.
  /// @return The timer every caller shares, at tick `0` at the first call.
  static CTimer *Get() {
    static CTimer timer;
    return &timer;
  }

  /// @brief Reads the clock.
  /// @return The ticks since the clock started, as the test moved it.
  unsigned GetClockTicks() const { return m_nTicks; }

  /// @brief Waits, which takes no time here.
  /// @param nMilliSeconds How long Circle would wait; unused.
  void MsDelay([[maybe_unused]] unsigned nMilliSeconds) {}

  /// @brief Moves the clock on.
  /// @param nTicks The ticks to add, microseconds.
  void Advance(unsigned nTicks) { m_nTicks += nTicks; }

 private:
  unsigned m_nTicks = 0;  ///< The ticks since the clock started; `0` at the start.
};

#endif  // PRVSLY_TESTS_CIRCLE_MACB_STUBS_TIMER_H_
