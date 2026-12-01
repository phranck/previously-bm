//
// watch_test.cpp
//
// Tests of core/watch: a signal held for a time, as the power button's
// debouncing and a display gone for a second use it (held_signal.hpp), and
// the port a display came into (plug_watch.hpp), whether the picture moves
// to it (port_to_show.hpp), and core 0's watch over core 1 with the beat
// core 1 gives it (core1_watch.hpp);
// against times worked out by hand.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "core/watch/core1_watch.hpp"
#include "core/watch/held_signal.hpp"
#include "core/watch/plug_watch.hpp"
#include "core/watch/port_to_show.hpp"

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
  TestWatch();
  return prvsly::test::Finish();
}
