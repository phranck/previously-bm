/**
 * @file idle_meter_test.cpp
 * @brief Tests the idle meter (`idle_meter.hpp`): a core that never waited, one that waits, one that waits more than once, and calls that make no sense.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/idle/idle_meter.hpp"
#include "core/testing/check.hpp"

#include <cstdint>

namespace {

using prvsly::IdleMeter;
using prvsly::test::Check;

constexpr const char *kName = "idle meter";
constexpr std::uint64_t kFirstBegin = 100;
constexpr std::uint64_t kFirstEnd = 400;
constexpr std::uint64_t kSecondBegin = 1000;
constexpr std::uint64_t kLater = 1500;

void TestACoreThatNeverWaitedHasNotWaited() {
  const IdleMeter meter;
  Check(meter.IdleAt(0) == 0 && meter.IdleAt(kLater) == 0, kName, "a core that never waited has waited no time, however late it is asked");
}

void TestAWaitingCoreIsIdleSinceItBegan() {
  IdleMeter meter;
  meter.BeginIdle(kFirstBegin);
  Check(meter.IdleAt(kFirstBegin) == 0, kName, "a wait that has just begun has taken no time");
  Check(meter.IdleAt(kFirstEnd) == kFirstEnd - kFirstBegin, kName, "a core still waiting is idle up to the moment asked about");
  Check(meter.IdleAt(kLater) == kLater - kFirstBegin, kName, "and the longer it waits the more it counts");
}

void TestAnEndedWaitStopsCounting() {
  IdleMeter meter;
  meter.BeginIdle(kFirstBegin);
  meter.EndIdle(kFirstEnd);
  Check(meter.IdleAt(kFirstEnd) == kFirstEnd - kFirstBegin, kName, "the time of a finished wait is kept");
  Check(meter.IdleAt(kLater) == kFirstEnd - kFirstBegin, kName, "a core that runs again is not idle any later");
}

void TestWaitsAddUp() {
  IdleMeter meter;
  meter.BeginIdle(kFirstBegin);
  meter.EndIdle(kFirstEnd);
  meter.BeginIdle(kSecondBegin);
  Check(meter.IdleAt(kSecondBegin) == kFirstEnd - kFirstBegin, kName, "a second wait starts from what the first took");
  Check(meter.IdleAt(kLater) == (kFirstEnd - kFirstBegin) + (kLater - kSecondBegin), kName, "and counts on from there");
  meter.EndIdle(kLater);
  Check(meter.IdleAt(kLater + kLater) == (kFirstEnd - kFirstBegin) + (kLater - kSecondBegin), kName, "both waits are kept once the second ends");
}

void TestACallThatChangesNothingChangesNothing() {
  IdleMeter running;
  running.EndIdle(kFirstEnd);
  Check(running.IdleAt(kLater) == 0, kName, "ending a wait that did not begin changes nothing");
  IdleMeter waiting;
  waiting.BeginIdle(kFirstBegin);
  waiting.BeginIdle(kFirstEnd);
  Check(waiting.IdleAt(kFirstEnd) == kFirstEnd - kFirstBegin, kName, "beginning a wait that goes on keeps its first beginning");
}

void TestAMomentBeforeTheLastChangeIsNotNegative() {
  IdleMeter meter;
  meter.BeginIdle(kFirstEnd);
  Check(meter.IdleAt(kFirstBegin) == 0, kName, "a moment before a wait began counts none of it");
  meter.EndIdle(kLater);
  Check(meter.IdleAt(kFirstBegin) == kLater - kFirstEnd, kName, "a moment before a finished wait still reads its whole time, which the reader clamps");
  IdleMeter backwards;
  backwards.BeginIdle(kFirstEnd);
  backwards.EndIdle(kFirstBegin);
  Check(backwards.IdleAt(kLater) == 0, kName, "a clock that went back ends a wait with no time, not a huge one");
  backwards.BeginIdle(kLater);
  Check(backwards.IdleAt(kLater + kFirstBegin) == kFirstBegin, kName, "and the next wait counts as any other");
}

void TestANewWaitNeverCountsMoreIdleTimeThanTheClockHasRun() {
  IdleMeter meter;
  meter.BeginIdle(kFirstBegin);
  meter.EndIdle(kFirstEnd);
  meter.BeginIdle(kFirstBegin);
  Check(meter.IdleAt(kFirstEnd) == kFirstEnd, kName, "a wait that begins when the idle time kept is already more than the clock reads counts the whole clock, no more");
}

}  // namespace

int main() {
  TestACoreThatNeverWaitedHasNotWaited();
  TestAWaitingCoreIsIdleSinceItBegan();
  TestAnEndedWaitStopsCounting();
  TestWaitsAddUp();
  TestACallThatChangesNothingChangesNothing();
  TestAMomentBeforeTheLastChangeIsNotNegative();
  TestANewWaitNeverCountsMoreIdleTimeThanTheClockHasRun();
  return prvsly::test::Finish();
}
