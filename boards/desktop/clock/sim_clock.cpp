/**
 * @file sim_clock.cpp
 * @brief The desktop simulator's clock: see `sim_clock.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/desktop/clock/sim_clock.hpp"

#include <cmath>
#include <thread>

namespace prvsly::desktop {

namespace {

/// How far below a refresh a time may fall and still count as that
/// refresh's: `1e-6` of a period, so a time that is a refresh's exactly but
/// for rounding counts as that refresh's rather than the one before.
/// `SimClock::Refreshes()` and `SimClock::WaitForRefresh()` add it to the
/// time in periods before they round down.
constexpr double kRounding = 1e-6;

}  // namespace

SimClock::SimClock(double refresh_rate) : m_fRefreshRate(refresh_rate) {}

void SimClock::UseRealTime() {
  m_bRealTime = true;
  m_Start = std::chrono::steady_clock::now();
  m_fNow = 0.0;
}

double SimClock::Now() {
  if (m_bRealTime) {
    m_fNow = HostSeconds();
  }
  return m_fNow;
}

void SimClock::Sleep(double seconds) {
  if (m_bRealTime) {
    std::this_thread::sleep_for(std::chrono::duration<double>{seconds});
    m_fNow = HostSeconds();
  } else {
    m_fNow += seconds;
  }
}

void SimClock::WaitForRefresh() {
  const double period = 1.0 / m_fRefreshRate;
  const double now = Now();
  const double next = (std::floor((now / period) + kRounding) + 1.0) * period;
  if (m_bRealTime) {
    std::this_thread::sleep_for(std::chrono::duration<double>{next - now});
    m_fNow = HostSeconds();
  } else {
    m_fNow = next;
  }
}

void SimClock::Show() {
  if (!m_bRealTime) {
    m_fNow += kShowSeconds;
  }
}

long SimClock::Refreshes() const { return static_cast<long>(std::floor((m_fNow * m_fRefreshRate) + kRounding)); }

double SimClock::HostSeconds() const {
  return std::chrono::duration<double>{std::chrono::steady_clock::now() - m_Start}.count();
}

}  // namespace prvsly::desktop
