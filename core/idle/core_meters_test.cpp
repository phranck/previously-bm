/**
 * @file core_meters_test.cpp
 * @brief Tests the cores' meters (`core_meters.hpp`): each core on its own, a core out of range, a board's own count of cores, and what the emulator on core 1 has cost.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/idle/core_meters.hpp"
#include "core/testing/check.hpp"

#include <cstddef>
#include <cstdint>

namespace {

using prvsly::kEmulatorCore;
using prvsly::test::Check;

/// The cores the meters keep in most tests: `4`, as many as a Pi has.
constexpr std::size_t kCores = 4;
/// The meters most tests keep.
using CoreMeters = prvsly::CoreMeters<kCores>;
/// The fewest cores a board can have: `2`, the kernel's and the emulator's.
constexpr std::size_t kFewestCores = 2;

constexpr const char *kName = "core meters";
constexpr std::uint64_t kBegin = 100;
constexpr std::uint64_t kEnd = 400;
constexpr std::uint64_t kLater = 1000;
constexpr std::uint64_t kEmulatorBegin = 500;
constexpr std::uint64_t kEmulatorWaits = 700;
constexpr std::uint64_t kEmulatorRuns = 800;
constexpr std::size_t kNotACore = kCores;
constexpr std::size_t kCoreZero = 0;
constexpr std::size_t kCoreTwo = 2;
constexpr std::uint64_t kInterruptWait = 300;     ///< How long a core waits until its interrupt comes, in ticks.
constexpr std::uint64_t kInterruptHandler = 40;   ///< How long the interrupt's handler runs, in ticks.

void TestACoreThatNeverWaitedHasBeenBusyAllTheTime() {
  const CoreMeters meters;
  Check(meters.BusyAt(kCoreZero, kLater) == kLater, kName, "a core that never waited was busy for all of the time");
}

void TestACoreIsBusyForTheTimeItDidNotWait() {
  CoreMeters meters;
  meters.BeginIdle(kCoreZero, kBegin);
  meters.EndIdle(kCoreZero, kEnd);
  Check(meters.BusyAt(kCoreZero, kLater) == kLater - (kEnd - kBegin), kName, "the time of a finished wait is not busy time");
  meters.BeginIdle(kCoreZero, kEnd + kBegin);
  Check(meters.BusyAt(kCoreZero, kLater) == kLater - (kEnd - kBegin) - (kLater - kEnd - kBegin), kName, "nor is the time of a wait that goes on");
}

void TestEveryCoreIsMeasuredOnItsOwn() {
  CoreMeters meters;
  meters.BeginIdle(kCoreTwo, kBegin);
  Check(meters.BusyAt(kCoreTwo, kLater) == kBegin, kName, "a core that waits from the start is busy until it begins to wait");
  Check(meters.BusyAt(kCoreZero, kLater) == kLater && meters.BusyAt(kEmulatorCore, kLater) == kLater, kName, "and the other cores are not affected");
}

void TestACoreOutOfRangeIsLeftAlone() {
  CoreMeters meters;
  meters.BeginIdle(kNotACore, kBegin);
  meters.EndIdle(kNotACore, kEnd);
  Check(meters.BusyAt(kNotACore, kLater) == 0, kName, "a core the Pi does not have was busy for none of the time");
  Check(meters.BusyAt(kCoreZero, kLater) == kLater, kName, "and asking after it changes none that it has");
}

void TestTheCountIsTheBoards() {
  prvsly::CoreMeters<kFewestCores> meters;
  meters.BeginIdle(kCoreTwo, kBegin);
  Check(meters.BusyAt(kCoreTwo, kLater) == 0 && meters.BusyAt(kEmulatorCore, kLater) == kLater, kName,
        "a board with two cores has no core 2, and its emulator's core is measured");
}

void TestNoEmulatorBeforeItBegan() {
  const CoreMeters meters;
  Check(!meters.Emulator(kLater), kName, "before the emulator began it has cost nothing and has no age");
}

void TestTheEmulatorCostsTheBusyTimeOfItsCoreSinceItBegan() {
  CoreMeters meters;
  meters.StartEmulator(kEmulatorBegin);
  meters.BeginIdle(kEmulatorCore, kEmulatorWaits);
  meters.EndIdle(kEmulatorCore, kEmulatorRuns);
  const auto cost = meters.Emulator(kLater);
  Check(cost && cost->uptime == kLater - kEmulatorBegin, kName, "the emulator's age is the time since it began");
  Check(cost && cost->busy == (kLater - kEmulatorBegin) - (kEmulatorRuns - kEmulatorWaits), kName, "and it was busy for that time less its core's waits");
}

void TestTimeBeforeTheEmulatorBeganIsNotItsCost() {
  CoreMeters meters;
  meters.BeginIdle(kEmulatorCore, kBegin);
  meters.EndIdle(kEmulatorCore, kEnd);
  meters.StartEmulator(kEmulatorBegin);
  const auto cost = meters.Emulator(kEmulatorBegin);
  Check(cost && cost->busy == 0 && cost->uptime == 0, kName, "what core 1 did before the emulator began is not charged to it");
}

/** @brief A clock the test moves on by hand, and the order the steps of a wait for an interrupt came in. */
struct InterruptClock {
  std::uint64_t now = kBegin;  ///< The clock's ticks; `kBegin` at the start.
  std::uint64_t masked_at = 0;  ///< When the interrupts were masked; `0` until they are.
  std::uint64_t waited_from = 0;  ///< When the wait began; `0` until it does.
};

void TestAnInterruptHandlerIsBusyTime() {
  CoreMeters meters;
  InterruptClock clock;
  meters.AwaitInterrupt(
      kCoreZero, [&clock] { return clock.now; }, [&clock] { clock.masked_at = clock.now; },
      [&clock] {
        clock.waited_from = clock.now;
        clock.now += kInterruptWait;
      },
      [&clock] { clock.now += kInterruptHandler; });
  Check(clock.masked_at == kBegin && clock.waited_from == kBegin, kName, "the interrupts are masked before the wait begins");
  Check(meters.BusyAt(kCoreZero, clock.now) == clock.now - kInterruptWait, kName, "the wait ends when the interrupt is taken, so its handler's time is busy time");
}

void TestAnInterruptThatWaitsAlreadyCostsNoWait() {
  CoreMeters meters;
  InterruptClock clock;
  meters.AwaitInterrupt(kCoreZero, [&clock] { return clock.now; }, [] {}, [] {}, [&clock] { clock.now += kInterruptHandler; });
  Check(meters.BusyAt(kCoreZero, clock.now) == clock.now, kName, "an interrupt that is pending before the wait leaves no time waited, and its handler is busy");
}

void TestAWaitForAnInterruptOutOfRangeIsLeftAlone() {
  CoreMeters meters;
  InterruptClock clock;
  meters.AwaitInterrupt(
      kNotACore, [&clock] { return clock.now; }, [] {}, [&clock] { clock.now += kInterruptWait; }, [&clock] { clock.now += kInterruptHandler; });
  Check(meters.BusyAt(kNotACore, clock.now) == 0 && meters.BusyAt(kCoreZero, clock.now) == clock.now, kName,
        "a core the Pi does not have still waits, and no core's time changes");
}

void TestTheEmulatorBeginsOnce() {
  CoreMeters meters;
  meters.StartEmulator(kEmulatorBegin);
  meters.StartEmulator(kEmulatorWaits);
  Check(meters.Emulator(kLater)->uptime == kLater - kEmulatorBegin, kName, "a second start changes nothing");
  Check(meters.Emulator(kBegin)->uptime == 0 && meters.Emulator(kBegin)->busy == 0, kName, "a moment before it began reads none, not a huge number");
}

}  // namespace

int main() {
  TestACoreThatNeverWaitedHasBeenBusyAllTheTime();
  TestACoreIsBusyForTheTimeItDidNotWait();
  TestEveryCoreIsMeasuredOnItsOwn();
  TestACoreOutOfRangeIsLeftAlone();
  TestTheCountIsTheBoards();
  TestNoEmulatorBeforeItBegan();
  TestTheEmulatorCostsTheBusyTimeOfItsCoreSinceItBegan();
  TestTimeBeforeTheEmulatorBeganIsNotItsCost();
  TestAnInterruptHandlerIsBusyTime();
  TestAnInterruptThatWaitsAlreadyCostsNoWait();
  TestAWaitForAnInterruptOutOfRangeIsLeftAlone();
  TestTheEmulatorBeginsOnce();
  return prvsly::test::Finish();
}
