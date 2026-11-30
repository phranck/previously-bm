//
// sim_clock_test.cpp
//
// Tests the desktop simulator's clock (boards/desktop/clock/sim_clock.hpp):
// virtual time moves only when the emulator waits, a refresh is waited for
// to its exact time, the refreshes are counted at the rate given and at a
// new one, and the live mode runs on the host's time.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "boards/desktop/clock/sim_clock.hpp"
#include "core/testing/check.hpp"

namespace {

using prvsly::desktop::SimClock;
using prvsly::test::Check;

constexpr const char *kName = "desktop clock";
constexpr double kRate = 64.0;  ///< A rate whose period, 1/64 s, is exact in binary.

void TestVirtual() {
  SimClock clock(kRate);
  Check(clock.Now() == 0.0 && clock.Now() == 0.0, kName, "virtual time stands still while nothing waits");
  clock.Sleep(0.5);
  Check(clock.Now() == 0.5 && clock.Refreshes() == 32, kName, "a wait moves it on, and the refreshes with it");
  clock.WaitForRefresh();
  Check(clock.Now() == 33.0 / kRate && clock.Refreshes() == 33, kName, "a refresh is waited for to its time");
  clock.WaitForRefresh();
  Check(clock.Refreshes() == 34, kName, "and the next one a period later");
  clock.Show();
  Check(clock.Now() == (34.0 / kRate) + SimClock::kShowSeconds && clock.Refreshes() == 34, kName,
        "a picture shown without waiting moves it on a little");
}

void TestRate() {
  SimClock clock(kRate);
  clock.Sleep(1.0);
  clock.SetRefreshRate(kRate / 2);
  Check(clock.RefreshRate() == kRate / 2 && clock.Refreshes() == 32, kName, "the refreshes counted at a new rate");
}

void TestRealTime() {
  SimClock clock(kRate);
  clock.UseRealTime();
  const double start = clock.Now();
  constexpr double kNap = 0.02;
  clock.Sleep(kNap);
  Check(clock.RealTime() && clock.Now() - start >= kNap, kName, "the live mode sleeps on the host's time");
  // The host decides how late after its time a sleep ends, so only the lower
  // bound is the clock's: it never wakes before the next refresh.
  (void)clock.Now();
  const long before = clock.Refreshes();
  clock.WaitForRefresh();
  Check(clock.Refreshes() > before, kName, "and wakes after a refresh's time");
}

}  // namespace

int main() {
  TestVirtual();
  TestRate();
  TestRealTime();
  return prvsly::test::Finish();
}
