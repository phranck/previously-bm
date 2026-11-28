//
// watch_test.cpp
//
// Tests of core/watch: the power button's debouncing (power_button.hpp)
// and core 0's watch over core 1 with the beat core 1 gives it
// (core1_watch.hpp); against times worked out by hand.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "core/watch/core1_watch.hpp"
#include "core/watch/power_button.hpp"

#include <chrono>

namespace {

using prvsly::test::Check;
using std::chrono::milliseconds;

void TestPowerButton() {
  const char *name = "power button";
  PowerButton button;
  Check(!button.Update(true, milliseconds{0}) && !button.Update(true, milliseconds{100}), name,
        "held since start up: doesn't count");
  Check(!button.Update(false, milliseconds{110}) && !button.Update(true, milliseconds{120}) &&
            !button.Update(true, milliseconds{169}),
        name, "released, then held for 49 ms: not yet");
  Check(button.Update(true, milliseconds{170}), name, "held for 50 ms: a press");
  Check(!button.Update(true, milliseconds{400}), name, "held on: no second press");
  Check(!button.Update(false, milliseconds{410}) && !button.Update(true, milliseconds{420}) &&
            button.Update(true, milliseconds{480}),
        name, "released and pressed again: another");
}

void TestWatch() {
  const char *name = "core 1 watch";
  Core1Watch watch;
  Check(watch.Look(0, milliseconds{10000}).kind == WatchEvent::Kind::None, name, "before the emulator starts: nothing");
  watch.Look(1, milliseconds{10000});
  Check(watch.Look(1, milliseconds{13000}).kind == WatchEvent::Kind::None, name, "3 s without a beat: not yet");
  Check(watch.Look(1, milliseconds{13001}).kind == WatchEvent::Kind::Stalled, name, "past 3 s: a stall");
  Check(watch.Look(1, milliseconds{20000}).kind == WatchEvent::Kind::None, name, "reported once");
  const WatchEvent resumed = watch.Look(2, milliseconds{20500});
  Check(resumed.kind == WatchEvent::Kind::Resumed && resumed.stalled_for == milliseconds{10500}, name,
        "moving again after 10.5 s");

  Core1Beat beat;
  Check(beat.Count() == 0 && beat.Stage() == Core1Stage::Starting, name, "no beat before core 1 starts");
  beat.Beat(Core1Stage::RunningTasks);
  Check(beat.Count() == 1 && beat.Stage() == Core1Stage::RunningTasks, name, "a beat counts and keeps its stage");
  Check(Core1StageName(Core1Stage::Starting) == "starting" &&
            Core1StageName(Core1Stage::RunningTasks) == "running Circle tasks" &&
            Core1StageName(Core1Stage::Sleeping) == "sleeping",
        name, "the stages' names in the log, first, middle and last");
}

}  // namespace

int main() {
  TestPowerButton();
  TestWatch();
  return prvsly::test::Finish();
}
