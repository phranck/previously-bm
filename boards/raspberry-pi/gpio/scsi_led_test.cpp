/**
 * @file scsi_led_test.cpp
 * @brief Tests which configured BCM GPIO may drive the SCSI activity LED.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/gpio/scsi_led.hpp"

#include "core/testing/check.hpp"

#include <optional>

namespace {

/** @brief Missing, negative and out-of-range settings leave the LED off. */
void TestDisabledAndOutOfRangeSettings() {
  constexpr const char *kName = "disabled settings";
  prvsly::test::Check(!prvsly::ScsiLedPin(-1), kName, "the default is off");
  prvsly::test::Check(!prvsly::ScsiLedPin(-2), kName, "another negative value is off");
  prvsly::test::Check(!prvsly::ScsiLedPin(28), kName, "a pin beyond the 40-pin header is refused");
  prvsly::test::Check(!prvsly::ScsiLedPin(100), kName, "a much larger value is refused");
}

/** @brief A free header pin is returned unchanged. */
void TestFreeHeaderPins() {
  constexpr const char *kName = "free pins";
  const std::optional<unsigned> pin = prvsly::ScsiLedPin(18);
  prvsly::test::Check(pin && *pin == 18, kName, "GPIO18 drives the LED");
  const std::optional<unsigned> first = prvsly::ScsiLedPin(0);
  prvsly::test::Check(first && *first == 0, kName, "GPIO0 is a header pin");
  const std::optional<unsigned> last = prvsly::ScsiLedPin(27);
  prvsly::test::Check(last && *last == 27, kName, "GPIO27 is the last header pin");
}

/** @brief Pins used by another kernel function cannot also drive the LED. */
void TestReservedPins() {
  constexpr const char *kName = "reserved pins";
  prvsly::test::Check(!prvsly::ScsiLedPin(14), kName, "GPIO14 stays with the serial port");
  prvsly::test::Check(!prvsly::ScsiLedPin(15), kName, "GPIO15 stays with the serial port");
  const std::optional<unsigned> pin = prvsly::ScsiLedPin(20);
  prvsly::test::Check(pin && *pin == 20, kName, "header GPIO20 is separate from the Pi 5 power button's BCM2712 GPIO");
}

}  // namespace

/**
 * @brief Runs the SCSI LED pin cases.
 * @return `0` when every check passes, `1` otherwise.
 */
int main() {
  TestDisabledAndOutOfRangeSettings();
  TestFreeHeaderPins();
  TestReservedPins();
  return prvsly::test::Finish();
}
