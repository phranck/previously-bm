/**
 * @file activity_test.cpp
 * @brief Tests the GPIO activity output against Circle's recording pin.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/gpio/activity.hpp"

#include "core/testing/check.hpp"

#include <circle/gpiopin.h>

#include <chrono>

namespace {

using namespace std::chrono_literals;

/// The header pin the tests drive: BCM GPIO `18`.
constexpr unsigned kPin = 18;
/// Another header pin, used to prove that a started output cannot be moved: BCM GPIO `19`.
constexpr unsigned kOtherPin = 19;

/**
 * @brief Whether any Circle pin has been assigned.
 * @return `true` where one has, `false` where every pin is untouched.
 */
bool AnyPinAssigned() {
  for (const TGPIOPinRecord &pin : CGPIOPin::Records()) {
    if (pin.assigned) {
      return true;
    }
  }
  return false;
}

/** @brief Without a configured pin, activity and updates touch no GPIO. */
void TestDisabledLeavesEveryPinAlone() {
  constexpr const char *kName = "disabled";
  CGPIOPin::Reset();
  prvsly::GpioActivity activity;
  activity.Trigger();
  activity.Update(0us);
  activity.Update(100ms);
  prvsly::test::Check(!AnyPinAssigned(), kName, "no pin is assigned");
}

/** @brief Starting selects the requested pin as a low output. */
void TestStartDrivesSelectedPinLow() {
  constexpr const char *kName = "start";
  CGPIOPin::Reset();
  prvsly::GpioActivity activity;
  prvsly::test::Check(activity.Start(kPin), kName, "a free, valid pin starts");
  const TGPIOPinRecord &pin = CGPIOPin::Records().at(kPin);
  prvsly::test::Check(pin.assigned && pin.mode == GPIOModeOutput, kName, "the selected pin is an output");
  prvsly::test::Check(pin.level == LOW, kName, "its LED starts off");
}

/** @brief An event turns the LED on for 30 ms, including the boundary behavior. */
void TestTriggerProducesVisiblePulse() {
  constexpr const char *kName = "pulse";
  CGPIOPin::Reset();
  prvsly::GpioActivity activity;
  static_cast<void>(activity.Start(kPin));
  activity.Update(0us);
  const unsigned start_writes = CGPIOPin::Records().at(kPin).writes;
  activity.Trigger();
  activity.Update(1ms);
  prvsly::test::Check(CGPIOPin::Records().at(kPin).level == HIGH, kName, "the event turns the LED on");
  activity.Update(30ms);
  prvsly::test::Check(CGPIOPin::Records().at(kPin).level == HIGH, kName, "the LED stays on before 30 ms have passed");
  activity.Update(31ms);
  prvsly::test::Check(CGPIOPin::Records().at(kPin).level == LOW, kName, "the LED goes off at 30 ms");
  activity.Update(32ms);
  prvsly::test::Check(CGPIOPin::Records().at(kPin).writes == start_writes + 2, kName, "only the two transitions write the pin");
}

/** @brief An event during a pulse extends it from that event. */
void TestRetriggerExtendsPulse() {
  constexpr const char *kName = "retrigger";
  CGPIOPin::Reset();
  prvsly::GpioActivity activity;
  static_cast<void>(activity.Start(kPin));
  activity.Trigger();
  activity.Update(0us);
  activity.Update(20ms);
  activity.Trigger();
  activity.Update(20ms);
  activity.Update(49ms);
  prvsly::test::Check(CGPIOPin::Records().at(kPin).level == HIGH, kName, "the extended pulse stays on");
  activity.Update(50ms);
  prvsly::test::Check(CGPIOPin::Records().at(kPin).level == LOW, kName, "the extended pulse ends 30 ms after the second event");
}

/** @brief Invalid pins and a second start leave the existing output alone. */
void TestStartRejectsInvalidPinAndRestart() {
  constexpr const char *kName = "start validation";
  CGPIOPin::Reset();
  prvsly::GpioActivity activity;
  prvsly::test::Check(!activity.Start(GPIO_PINS), kName, "a pin beyond Circle's range is refused");
  prvsly::test::Check(!AnyPinAssigned(), kName, "the invalid pin touches nothing");
  prvsly::test::Check(activity.Start(kPin), kName, "the valid pin starts");
  prvsly::test::Check(!activity.Start(kOtherPin), kName, "a second start is refused");
  prvsly::test::Check(!CGPIOPin::Records().at(kOtherPin).assigned, kName, "the second pin stays untouched");
}

}  // namespace

/**
 * @brief Runs the GPIO activity cases.
 * @return `0` when every check passes, `1` otherwise.
 */
int main() {
  TestDisabledLeavesEveryPinAlone();
  TestStartDrivesSelectedPinLow();
  TestTriggerProducesVisiblePulse();
  TestRetriggerExtendsPulse();
  TestStartRejectsInvalidPinAndRestart();
  return prvsly::test::Finish();
}
