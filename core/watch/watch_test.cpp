//
// watch_test.cpp
//
// Tests of core/watch: a signal held for a time, as the power button's
// debouncing and a display gone for a second use it (held_signal.hpp), and
// the port a display came into (plug_watch.hpp), whether the picture moves
// to it, and where the console and the cube's own display go as displays
// come and go (display_plan.hpp), and core 0's watch over core 1 with the beat
// core 1 gives it (core1_watch.hpp);
// against times worked out by hand.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "core/watch/core1_watch.hpp"
#include "core/watch/held_signal.hpp"
#include "core/watch/display_plan.hpp"
#include "core/watch/plug_watch.hpp"

#include <array>
#include <chrono>
#include <optional>

namespace {

using prvsly::test::Check;
using std::chrono::milliseconds;

/// The power button's hold in the test: `50` ms, the Pi 5's debounce time.
constexpr milliseconds kButtonHold{50};
/// The display's hold in the test: `1000` ms, a second without a display.
constexpr milliseconds kDisplayHold{1000};

void TestPowerButton() {
  const char *name = "power button";
  HeldSignal button{kButtonHold};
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

void TestDisplayGone() {
  const char *name = "display gone";
  HeldSignal gone{kDisplayHold};
  Check(!gone.Update(true, milliseconds{0}) && !gone.Update(true, milliseconds{5000}), name,
        "no display since start up: doesn't count");
  Check(!gone.Update(false, milliseconds{6000}) && !gone.Update(true, milliseconds{6100}) &&
            !gone.Update(true, milliseconds{7099}),
        name, "plugged in, then gone for 999 ms: not yet");
  Check(!gone.Update(false, milliseconds{7099}) && !gone.Update(true, milliseconds{7200}) &&
            !gone.Update(true, milliseconds{8199}),
        name, "back for a moment: the second starts again");
  Check(gone.Update(true, milliseconds{8200}), name, "gone for a second: counts");
  Check(!gone.Update(true, milliseconds{20000}), name, "gone on: counts once");
}

void TestDisplayCame() {
  const char *name = "display came";
  PlugWatch<2> plugs{kDisplayHold};
  Check(!plugs.Update({true, false}, milliseconds{0}) && !plugs.Update({true, false}, milliseconds{5000}), name,
        "a display since start up: doesn't count");
  Check(!plugs.Update({true, true}, milliseconds{6000}) && !plugs.Update({true, true}, milliseconds{6999}), name,
        "plugged into the second port for 999 ms: not yet");
  Check(plugs.Update({true, true}, milliseconds{7000}) == 1U, name, "plugged for a second: the second port came");
  Check(!plugs.Update({true, true}, milliseconds{20000}), name, "plugged on: counts once");
  Check(!plugs.Update({false, false}, milliseconds{21000}) && !plugs.Update({true, true}, milliseconds{21100}) &&
            plugs.Update({true, true}, milliseconds{22100}) == 0U,
        name, "both plugged again at once: the first port came");
  Check(!plugs.Update({true, true}, milliseconds{22200}), name, "and neither counts again while both stay");
}

void TestPortToShow() {
  const char *name = "port to show";
  Check(PortToShow<2>(0U, 1U, {true, true}) == std::nullopt, name,
        "HDMI0 shows the picture and stays plugged: a display on HDMI1 doesn't take it");
  Check(PortToShow<2>(0U, 1U, {false, true}) == 1U, name, "HDMI0's display is gone: HDMI1 takes the picture");
  Check(PortToShow<2>(0U, 0U, {true, false}) == 0U, name, "HDMI0 plugged in again: it takes the picture anew");
  Check(PortToShow<2>(std::nullopt, 1U, {true, true}) == 1U, name, "the picture on no port: HDMI1 takes it");
  Check(PortToShow<2>(1U, 0U, {true, true}) == std::nullopt, name,
        "HDMI1 shows it and stays plugged: a display on HDMI0 doesn't take it");
}

/// HDMI0, the first port.
constexpr unsigned kHdmi0 = 0;
/// HDMI1, the second port.
constexpr unsigned kHdmi1 = 1;
/// Both ports with a display.
constexpr std::array<bool, 2> kBoth{true, true};
/// A display on HDMI0 alone.
constexpr std::array<bool, 2> kHdmi0Only{true, false};
/// A display on HDMI1 alone.
constexpr std::array<bool, 2> kHdmi1Only{false, true};
/// No display on either port.
constexpr std::array<bool, 2> kNone{false, false};

/** @brief The console's port, for each case of plugging seen on next4 and next5. */
void TestPlanConsole() {
  const char *name = "plan console";
  ConsolePlan plan = PlanConsole<2>(std::nullopt, {.came = kHdmi0, .went = std::nullopt}, kHdmi0Only);
  Check(plan.take == kHdmi0, name, "started without a display, one plugged into HDMI0: HDMI0 is taken");
  plan = PlanConsole<2>(std::nullopt, {.came = kHdmi1, .went = std::nullopt}, kHdmi1Only);
  Check(plan.take == kHdmi1, name, "started without a display, one plugged into HDMI1: HDMI1 is taken");
  plan = PlanConsole<2>(kHdmi0, {.came = std::nullopt, .went = kHdmi0}, kNone);
  Check(!plan.take && !plan.left, name, "HDMI0's display unplugged, no other: the console stays, nothing is taken");
  plan = PlanConsole<2>(kHdmi0, {.came = kHdmi0, .went = std::nullopt}, kHdmi0Only);
  Check(plan.take == kHdmi0, name, "HDMI0's display plugged in again: HDMI0 is taken anew, for its own mode");
  plan = PlanConsole<2>(kHdmi0, {.came = kHdmi1, .went = std::nullopt}, kHdmi1Only);
  Check(plan.take == kHdmi1, name, "the cable moved from HDMI0 to HDMI1: HDMI1 is taken");
  plan = PlanConsole<2>(kHdmi1, {.came = kHdmi0, .went = std::nullopt}, kHdmi0Only);
  Check(plan.take == kHdmi0, name, "the cable moved from HDMI1 to HDMI0: HDMI0 is taken");
  plan = PlanConsole<2>(kHdmi1, {.came = kHdmi0, .went = std::nullopt}, kBoth);
  Check(!plan.take && plan.kept == kHdmi1, name,
        "the console on HDMI1, a second display came into HDMI0: the console stays on HDMI1");
  plan = PlanConsole<2>(kHdmi0, {.came = kHdmi1, .went = std::nullopt}, kBoth);
  Check(!plan.take && plan.kept == kHdmi0, name, "a second display came into HDMI1: the console stays on HDMI0");
  plan = PlanConsole<2>(kHdmi0, {.came = std::nullopt, .went = kHdmi0}, kHdmi1Only);
  Check(plan.take == kHdmi1 && plan.left == kHdmi0, name,
        "HDMI0's display unplugged while HDMI1 has one: the console moves to HDMI1");
  plan = PlanConsole<2>(kHdmi0, {.came = std::nullopt, .went = kHdmi1}, kHdmi0Only);
  Check(!plan.take && !plan.left, name, "the second display unplugged: the console stays on HDMI0");
}

/** @brief The cube's own display, for each case seen on next5. */
void TestPlanSecond() {
  const char *name = "plan second";
  SecondPlan plan = PlanSecond<2>({.console = kHdmi0, .opened = true, .two_screens = true, .plugged = kBoth});
  Check(plan.step == SecondStep::Show && plan.port == kHdmi1, name,
        "both outputs, the cube's display opened: it goes on HDMI1");
  plan = PlanSecond<2>({.console = kHdmi1, .opened = true, .two_screens = true, .plugged = kBoth});
  Check(plan.step == SecondStep::Show && plan.port == kHdmi0, name,
        "the console on HDMI1, a display on HDMI0: the cube's display goes on HDMI0");
  plan = PlanSecond<2>(
      {.console = kHdmi0, .shown = kHdmi1, .came = kHdmi1, .opened = true, .two_screens = true, .plugged = kBoth});
  Check(plan.step == SecondStep::Show && plan.port == kHdmi1, name,
        "the second display plugged in again: HDMI1 is taken anew, for its own mode");
  plan = PlanSecond<2>({.console = kHdmi0, .shown = kHdmi1, .opened = true, .two_screens = true, .plugged = kBoth});
  Check(plan.step == SecondStep::Keep, name, "nothing changed on HDMI1: the cube's display stays");
  plan = PlanSecond<2>({.console = kHdmi0, .shown = kHdmi1, .opened = true, .two_screens = true, .plugged = kHdmi0Only});
  Check(plan.step == SecondStep::Release, name, "the second display unplugged: the cube's display goes");
  plan = PlanSecond<2>({.console = kHdmi1, .shown = std::nullopt, .opened = true, .two_screens = true, .plugged = kHdmi1Only});
  Check(plan.step == SecondStep::Release, name, "the console moved to the only display: no cube's display");
  plan = PlanSecond<2>({.console = kHdmi0, .opened = false, .two_screens = true, .plugged = kBoth});
  Check(plan.step == SecondStep::Release, name, "a NeXT without a NeXTdimension: none");
  plan = PlanSecond<2>({.console = kHdmi0, .opened = true, .two_screens = false, .plugged = kBoth});
  Check(plan.step == SecondStep::Release, name, "a Pi 4: none");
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
  TestDisplayGone();
  TestDisplayCame();
  TestPortToShow();
  TestPlanConsole();
  TestPlanSecond();
  TestWatch();
  return prvsly::test::Finish();
}
