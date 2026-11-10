//
// timer.h
//
// Stands in for Circle's `CTimer` in the TCP tests,
// `tests/circle/tcp_*_test.cpp`, and in the DHCP test,
// `tests/circle/dhcp_domain_name_test.cpp`. A TCP connection reads the time
// for its initial sequence number and starts timers for its retransmissions
// and its TIME-WAIT (`lib/net/tcpconnection.cpp`). The test moves the time by
// hand. The timer keeps a record of the kernel timers that are started and not
// yet cancelled, so a test can count them. A timer runs only when the test
// calls `ExpireAll()`, so the segments a test looks at are the ones the
// connection answers with, never a retransmission.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_TOOLS_PATCHES_TIMER_H_
#define PRVSLY_TOOLS_PATCHES_TIMER_H_

#include <circle/types.h>

#include <algorithm>
#include <vector>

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
/// recorded and run only when the test says so.
class CTimer {
 public:
  /// @brief A kernel timer that was started and not yet cancelled, as
  /// `StartKernelTimer()` was given it.
  struct TLiveTimer {
    /// The handle `StartKernelTimer()` returned, never `0`; default `0`.
    TKernelTimerHandle handle = 0;
    /// What Circle calls when the timer runs; default `nullptr`.
    TKernelTimerHandler *handler = nullptr;
    /// What Circle passes on as the handler's `pParam`; default `nullptr`.
    void *param = nullptr;
    /// What Circle passes on as the handler's `pContext`, for a TCP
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

  /// @brief Starts a timer, which runs only in `ExpireAll()`, and records it as live.
  /// @param delay How long Circle would wait; unused.
  /// @param handler What Circle calls when the timer runs; recorded.
  /// @param param What Circle passes on; recorded.
  /// @param context What Circle passes on; recorded.
  /// @return A handle, never `0`, the next one for each timer.
  TKernelTimerHandle StartKernelTimer([[maybe_unused]] unsigned delay, TKernelTimerHandler *handler, void *param,
                                      void *context) {
    m_Live.push_back({++m_LastHandle, handler, param, context});
    return m_LastHandle;
  }

  /// @brief Stops a timer: takes it off the record of live timers.
  /// @param timer The timer's handle; one that is not live changes nothing.
  void CancelKernelTimer(TKernelTimerHandle timer) {
    const auto found = std::ranges::find(m_Live, timer, &TLiveTimer::handle);
    if (found != m_Live.end()) {
      m_Live.erase(found);
    }
  }

  /// @brief Counts the timers that were started and not yet cancelled.
  /// @return The count, `0` or more.
  unsigned LiveTimers() const { return static_cast<unsigned>(m_Live.size()); }

  /// @brief Runs every timer that is live now, in the order they were started,
  /// as Circle does when each runs out: the timer leaves the record before its
  /// handler is called. A timer that an earlier handler cancelled does not
  /// run, and a timer a handler starts stays live.
  void ExpireAll() {
    const std::vector<TLiveTimer> due = m_Live;
    for (const TLiveTimer &timer : due) {
      const auto found = std::ranges::find(m_Live, timer.handle, &TLiveTimer::handle);
      if (found == m_Live.end()) {
        continue;
      }
      m_Live.erase(found);
      timer.handler(timer.handle, timer.param, timer.context);
    }
  }

 private:
  /// The whole seconds `GetTime()` returns; default `0`, set by `SetClock()`.
  unsigned m_Seconds = 0;
  /// The ticks `GetTicks()` returns; default `0`, set by `SetClock()`.
  unsigned m_Ticks = 0;
  /// The handle `StartKernelTimer()` gave last; default `0`, so the first
  /// handle is `1`.
  TKernelTimerHandle m_LastHandle = 0;
  /// The live timers in the order they were started; default none.
  std::vector<TLiveTimer> m_Live;
};

#endif  // PRVSLY_TOOLS_PATCHES_TIMER_H_
