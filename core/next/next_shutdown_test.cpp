//
// next_shutdown_test.cpp
//
// Tests the Pi's request waiting for the NeXT (core/next/next_shutdown.hpp):
// what the Pi does once the NeXT has switched itself off, a later request in
// place of an earlier one, the wait running out once and only after its time,
// a NeXT switching itself off without a request, a request asked again
// starting the wait anew, a restart that still waits after its lapse and
// restarts the Pi once the NeXT has switched itself off, and a start of the
// NeXT with the Pi left on, which still waits after its lapse as a restart
// does, and when NeXTSTEP's Power panel is looked for while a request waits.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/next/next_shutdown.hpp"

#include "core/testing/check.hpp"

namespace {

using prvsly::next::NextShutdown;
using prvsly::next::PiPower;
using prvsly::test::Check;

constexpr const char *kName = "next shutdown";
/// A time the tests start from, in seconds.
constexpr double kStart = 100.0;

void TestSwitchedOff() {
  NextShutdown shutdown;
  Check(!shutdown.Waiting() && !shutdown.SwitchedOff(), kName, "nothing waits, and a NeXT switched off asks nothing of the Pi");
  shutdown.Ask(PiPower::Restart, kStart);
  shutdown.Ask(PiPower::Off, kStart + 1.0);
  Check(shutdown.Waiting(), kName, "a request waits");
  Check(shutdown.SwitchedOff() == PiPower::Off && !shutdown.Waiting() && !shutdown.SwitchedOff(), kName,
        "once the NeXT switched itself off the Pi does the later request, once");
}

void TestLapse() {
  NextShutdown shutdown;
  Check(!shutdown.LapsedAt(kStart), kName, "without a request nothing lapses");
  shutdown.Ask(PiPower::Off, kStart);
  Check(!shutdown.LapsedAt(kStart + NextShutdown::kWaitSeconds - 1.0) && shutdown.Waiting(), kName,
        "a request waits its time");
  Check(shutdown.LapsedAt(kStart + NextShutdown::kWaitSeconds) == PiPower::Off && !shutdown.Waiting() &&
            !shutdown.LapsedAt(kStart + NextShutdown::kWaitSeconds + 1.0) && !shutdown.SwitchedOff(),
        kName, "then lapses once, and a NeXT switching itself off later asks nothing of the Pi");
  shutdown.Ask(PiPower::Off, kStart);
  shutdown.Ask(PiPower::Off, kStart + NextShutdown::kWaitSeconds - 1.0);
  Check(!shutdown.LapsedAt(kStart + NextShutdown::kWaitSeconds), kName, "a request asked again waits anew");
}

void TestLapsedRestart() {
  NextShutdown shutdown;
  shutdown.Ask(PiPower::Restart, kStart);
  Check(shutdown.LapsedAt(kStart + NextShutdown::kWaitSeconds) == PiPower::Restart && shutdown.Waiting(), kName,
        "a restart's wait runs out, and the restart still waits");
  Check(!shutdown.LapsedAt(kStart + NextShutdown::kWaitSeconds + 1.0) && shutdown.Waiting(), kName,
        "it lapses once");
  Check(shutdown.SwitchedOff() == PiPower::Restart && !shutdown.Waiting(), kName,
        "a NeXT switching itself off after the lapse restarts the Pi, once");
  shutdown.Ask(PiPower::Restart, kStart);
  Check(shutdown.LapsedAt(kStart + NextShutdown::kWaitSeconds) == PiPower::Restart, kName,
        "a restart asked again after a lapse lapses again");
}

void TestStaysOn() {
  NextShutdown shutdown;
  shutdown.Ask(PiPower::StaysOn, kStart);
  Check(shutdown.SwitchedOff() == PiPower::StaysOn && !shutdown.Waiting(), kName,
        "a NeXT that switched itself off in time starts again, once, and the Pi stays on");
  shutdown.Ask(PiPower::StaysOn, kStart);
  Check(shutdown.LapsedAt(kStart + NextShutdown::kWaitSeconds) == PiPower::StaysOn && shutdown.Waiting() &&
            !shutdown.LapsedAt(kStart + NextShutdown::kWaitSeconds + 1.0),
        kName, "the NeXT's start lapses once and still waits, as a restart of the Pi does");
  Check(shutdown.SwitchedOff() == PiPower::StaysOn && !shutdown.Waiting(), kName,
        "a NeXT that switches itself off after the lapse starts again with its new settings, once");
}

void TestPanelLooks() {
  NextShutdown shutdown;
  Check(!shutdown.PanelLookDue(kStart), kName, "without a request nobody looks for the Power panel");
  shutdown.Ask(PiPower::Off, kStart);
  Check(!shutdown.PanelLookDue(kStart), kName, "nor for a person's, who may still cancel");
  shutdown.Ask(PiPower::StaysOn, kStart, prvsly::next::PanelAnswer::Requests);
  Check(shutdown.PanelLookDue(kStart) && !shutdown.PanelLookDue(kStart + NextShutdown::kPanelLookSeconds - 0.01) &&
            shutdown.PanelLookDue(kStart + NextShutdown::kPanelLookSeconds),
        kName, "while a request waits the panel is looked for at once, and then every look's seconds");
  const double answered = kStart + NextShutdown::kPanelLookSeconds;
  shutdown.PanelAnswered(answered);
  Check(!shutdown.PanelLookDue(answered + NextShutdown::kPanelAnswerGapSeconds - 0.01) &&
            shutdown.PanelLookDue(answered + NextShutdown::kPanelAnswerGapSeconds),
        kName, "after an answer nobody looks until the panel had time to go");
  static_cast<void>(shutdown.SwitchedOff());
  Check(!shutdown.PanelLookDue(answered + (2 * NextShutdown::kPanelAnswerGapSeconds)), kName,
        "and once the NeXT switched itself off nobody looks");
}

}  // namespace

int main() {
  TestSwitchedOff();
  TestLapse();
  TestLapsedRestart();
  TestStaysOn();
  TestPanelLooks();
  return prvsly::test::Finish();
}
