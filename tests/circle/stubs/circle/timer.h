//
// timer.h
//
// Stands in for Circle's `CTimer` in the TCP tests,
// `tests/circle/tcp_repeated_syn_test.cpp` and
// `tests/circle/tcp_reset_timer_test.cpp`, and in the DHCP test,
// `tests/circle/dhcp_domain_name_test.cpp`. A TCP connection reads the time
// for its initial sequence number and starts timers for its retransmissions
// (`lib/net/tcpconnection.cpp`). The test moves the time by hand. The timer
// keeps a record of the kernel timers that are started and not yet cancelled,
// so a test can count them, and no timer ever runs: the segments a test looks
// at are the ones the connection answers with, never a retransmission.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_TOOLS_PATCHES_TIMER_H_
#define PRVSLY_TOOLS_PATCHES_TIMER_H_

#include <circle/types.h>

#include <array>
#include <cstdio>
#include <cstdlib>

/// @brief Ticks per second, as Circle's `timer.h` defines it: `100`. The
/// initial sequence number of a TCP connection counts in ticks.
#define HZ 100

/// @brief Names a kernel timer, as Circle's `timer.h` does: nonzero for a
/// running timer, `0` for none.
typedef uintptr TKernelTimerHandle;

/// @brief What a kernel timer calls when it runs, as Circle's `timer.h`
/// declares it.
typedef void TKernelTimerHandler(TKernelTimerHandle hTimer, void *pParam, void *pContext);

/// @brief Circle's timer, with a clock the test sets and timers that are
/// recorded and never run.
class CTimer {
 public:
  /// @brief The most kernel timers the record holds at once: `16`. A TCP
  /// connection runs at most three (`TTCPTimer` in Circle's
  /// `tcpconnection.h`), and a test runs a few connections. A test that starts
  /// more stops with a message (`StartKernelTimer()`).
  static constexpr unsigned kMaxLiveTimers = 16;

  /// @brief A kernel timer that was started and not yet cancelled, as
  /// `StartKernelTimer()` was given it.
  struct TLiveTimer {
    /// The handle `StartKernelTimer()` returned; `0`, the default, marks a
    /// free entry of the record.
    TKernelTimerHandle handle = 0;
    /// What Circle would call when the timer runs; default `nullptr`.
    TKernelTimerHandler *handler = nullptr;
    /// What Circle would pass on as the handler's `pParam`; default `nullptr`.
    void *param = nullptr;
    /// What Circle would pass on as the handler's `pContext`, for a TCP
    /// connection the connection itself; default `nullptr`.
    void *context = nullptr;
  };

  /// @brief The one timer.
  /// @return The timer every caller shares, made at the first call, at
  /// time `0`, tick `0`, with no live timer.
  static CTimer *Get() {
    static CTimer timer;
    return &timer;
  }

  /// @brief Sets the clock.
  /// @param seconds The whole seconds since the clock started; `GetTime()`
  /// returns them. Default `0`.
  /// @param ticks The ticks since the clock started; `GetTicks()` returns
  /// them, and the initial sequence number of a connection uses the part of
  /// them within a second (modulo `HZ`). Default `0`.
  void SetClock(unsigned seconds, unsigned ticks) {
    m_Seconds = seconds;
    m_Ticks = ticks;
  }

  /// @brief Reads the ticks.
  /// @return The ticks the test set.
  unsigned GetTicks() const { return m_Ticks; }

  /// @brief Reads the time.
  /// @return The whole seconds the test set.
  unsigned GetTime() const { return m_Seconds; }

  /// @brief Reads the seconds since the system started, which the DHCP client
  /// times its lease with (`lib/net/dhcpclient.cpp`).
  /// @return The whole seconds the test set, the same as `GetTime()`.
  unsigned GetUptime() const { return m_Seconds; }

  /// @brief Reads the clock's ticks, which the DHCP client mixes into its
  /// transaction ID (`lib/net/dhcpclient.cpp`).
  /// @return The ticks the test set, the same as `GetTicks()`.
  unsigned GetClockTicks() const { return m_Ticks; }

  /// @brief Starts a timer that never runs, and records it as live.
  /// @param delay How long Circle would wait; unused.
  /// @param handler What Circle would call; recorded.
  /// @param param What Circle would pass on; recorded.
  /// @param context What Circle would pass on; recorded.
  /// @return A handle, never `0`, the next one for each timer. With
  /// `kMaxLiveTimers` timers live already, the program stops with a message
  /// instead, because the record would lose the timer.
  TKernelTimerHandle StartKernelTimer([[maybe_unused]] unsigned delay, TKernelTimerHandler *handler, void *param,
                                      void *context) {
    for (TLiveTimer &entry : m_Live) {
      if (entry.handle == 0) {
        entry = {++m_LastHandle, handler, param, context};
        return entry.handle;
      }
    }
    static_cast<void>(std::fprintf(stderr, "timer stub: more than %u live timers\n", kMaxLiveTimers));
    std::abort();
  }

  /// @brief Stops a timer: takes it off the record of live timers.
  /// @param timer The timer's handle; one that is not live changes nothing.
  void CancelKernelTimer(TKernelTimerHandle timer) {
    for (TLiveTimer &entry : m_Live) {
      if (entry.handle == timer) {
        entry = {};
        return;
      }
    }
  }

  /// @brief Counts the timers that were started and not yet cancelled.
  /// @return The count, from `0` to `kMaxLiveTimers`.
  unsigned LiveTimers() const {
    unsigned count = 0;
    for (const TLiveTimer &entry : m_Live) {
      if (entry.handle != 0) {
        count++;
      }
    }
    return count;
  }

 private:
  /// The whole seconds `GetTime()` returns; default `0`, set by `SetClock()`.
  unsigned m_Seconds = 0;
  /// The ticks `GetTicks()` returns; default `0`, set by `SetClock()`.
  unsigned m_Ticks = 0;
  /// The handle `StartKernelTimer()` gave last; default `0`, so the first
  /// handle is `1`.
  TKernelTimerHandle m_LastHandle = 0;
  /// The live timers, one entry each, with free entries (handle `0`) between
  /// them; default all free.
  std::array<TLiveTimer, kMaxLiveTimers> m_Live{};
};

#endif  // PRVSLY_TOOLS_PATCHES_TIMER_H_
