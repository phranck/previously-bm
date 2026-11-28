/**
 * @file clock.cpp
 * @brief The Pi's clock: see `clock.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/network/clock.hpp"
#include "boards/raspberry-pi/network/clock_pauses.hpp"

#include "boards/raspberry-pi/circle/headers.hpp"
#include "boards/raspberry-pi/circle/prompt_rounds.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "boards/raspberry-pi/network/log_source.hpp"
#include "core/network/time_zone.hpp"

#include <circle/sched/scheduler.h>
#include <circle/sched/task.h>
#include <circle/timer.h>

#include <reent.h>
#include <stdlib.h>
#include <time.h>

#include <array>
#include <atomic>

namespace prvsly {

namespace {

/// The NTP servers asked: `"pool.ntp.org"`, resolved before each attempt.
/// Without an answer the log warns `"Cannot find the NTP server
/// pool.ntp.org"`.
constexpr const char *kNtpServer = "pool.ntp.org";
/// The environment variable the C library reads the time zone from: `"TZ"`.
constexpr const char *kTimeZoneVariable = "TZ";
/// Seconds between two looks at whether the network is running: `1`.
constexpr unsigned kWaitSeconds = 1;
/// Room for the time zone's POSIX name and its NUL: `16` bytes, more than
/// the longest name's `9`, such as `"UTC-14:00"`.
constexpr std::size_t kTimeZoneNameBytes = 16;

/// Whether the time came from NTP once (`ClockSet()`); `false` at the start. The clock's task writes it and the admin's tasks read it, so it is atomic.
std::atomic<bool> g_ClockSet{false};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one clock's state, see above

/** @brief Sets the time from NTP, for as long as the Pi runs. */
class ClockTask : public CTask {
public:
  /**
   * @brief Registers the task with Circle's scheduler, which runs it, as
   *        `"ntp"`.
   * @param network The network, which lives as long as the Pi runs.
   */
  explicit ClockTask(CNetSubSystem *network) : m_pNetwork(network) { SetName("ntp"); }

  /**
   * @brief Waits for the network, then sets the time now and again after
   *        each pause `ClockPauses` gives: `kRefreshSeconds` after a
   *        success, and after a failure seconds that grow up to
   *        `kRetrySeconds` until the first success, `kRetrySeconds` after it.
   */
  void Run() override {
    while (!m_pNetwork->IsRunning()) {
      CScheduler::Get()->Sleep(kWaitSeconds);
    }
    ClockPauses pauses;
    for (;;) {
      CScheduler::Get()->Sleep(pauses.After(SetTimeOnce()));
    }
  }

private:
  /**
   * @brief Asks the NTP server for the time and sets it, as UTC, and logs
   *        `"Time set from NTP: "` with the seconds since 1970.
   * @return `true` if the time was set; `false`, with a warning in the log,
   *         if the server's name didn't resolve, it gave no time, or
   *         Circle's timer refused it.
   */
  bool SetTimeOnce() {
    // The answers of DNS and NTP cross Circle's tasks as the admin's frames do, and one that is late fails the attempt, which is repeated after the pause `ClockPauses` gives.
    const PromptRoundsHold hold;
    CIPAddress server;
    CDNSClient dns(m_pNetwork);
    if (!dns.Resolve(kNtpServer, &server)) {
      LogLine(kNetworkLogSource, LogWarning) << "Cannot find the NTP server " << kNtpServer;
      return false;
    }
    CNTPClient client(m_pNetwork);
    const unsigned seconds = client.GetTime(server);
    if (seconds == 0) {
      LogLine(kNetworkLogSource, LogWarning) << "No time from the NTP server " << kNtpServer;
      return false;
    }
    if (!CTimer::Get()->SetTime(seconds, FALSE)) {
      LogLine(kNetworkLogSource, LogWarning) << "Cannot set the time from NTP";
      return false;
    }
    g_ClockSet.store(true);
    LogLine(kNetworkLogSource, LogNotice) << "Time set from NTP: " << seconds << " s since 1970, UTC";
    return true;
  }

  CNetSubSystem *m_pNetwork;  ///< The network, from the constructor.
};

}  // namespace

bool SetTimeZone(int minutes_east) {
  std::array<char, kTimeZoneNameBytes> name{};
  if (PosixTimeZone(minutes_east, name) == 0 || _setenv_r(_REENT, kTimeZoneVariable, name.data(), 1) != 0) {
    return false;
  }
  _tzset_r(_REENT);
  return CTimer::Get()->SetTimeZone(minutes_east) != FALSE;
}

void StartClock(CNetSubSystem *network) {
  // Circle's scheduler owns its tasks once they are constructed.
  new ClockTask(network);  // NOLINT(cppcoreguidelines-owning-memory): the scheduler deletes it when it ends, which it never does
}

bool ClockSet() { return g_ClockSet.load(); }

}  // namespace prvsly
