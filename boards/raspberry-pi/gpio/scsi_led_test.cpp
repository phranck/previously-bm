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

/// A fan on header GPIO18, as `gpiofanpin=18` in `cmdline.txt` gives Circle's CPU throttle.
constexpr unsigned kHeaderFanPin = 18;
/// The Pi 5's fan connector, GPIO `45`, which is not on the 40-pin header.
constexpr unsigned kPi5FanConnector = 45;

/** @brief Missing, negative and out-of-range settings leave the LED off. */
void TestDisabledAndOutOfRangeSettings() {
  constexpr const char *kName = "disabled settings";
  prvsly::test::Check(!prvsly::ScsiLedPin(-1, prvsly::FanPin{}), kName, "the default is off");
  prvsly::test::Check(!prvsly::ScsiLedPin(-2, prvsly::FanPin{}), kName, "another negative value is off");
  prvsly::test::Check(!prvsly::ScsiLedPin(28, prvsly::FanPin{}), kName, "a pin beyond the 40-pin header is refused");
  prvsly::test::Check(!prvsly::ScsiLedPin(100, prvsly::FanPin{}), kName, "a much larger value is refused");
}

/** @brief A free header pin is returned unchanged. */
void TestFreeHeaderPins() {
  constexpr const char *kName = "free pins";
  const std::optional<unsigned> pin = prvsly::ScsiLedPin(18, prvsly::FanPin{});
  prvsly::test::Check(pin && *pin == 18, kName, "GPIO18 drives the LED");
  const std::optional<unsigned> first = prvsly::ScsiLedPin(0, prvsly::FanPin{});
  prvsly::test::Check(first && *first == 0, kName, "GPIO0 is a header pin, and no fan pin is not GPIO0");
  const std::optional<unsigned> last = prvsly::ScsiLedPin(27, prvsly::FanPin{});
  prvsly::test::Check(last && *last == 27, kName, "GPIO27 is the last header pin");
}

/** @brief Pins used by another kernel function cannot also drive the LED. */
void TestReservedPins() {
  constexpr const char *kName = "reserved pins";
  prvsly::test::Check(!prvsly::ScsiLedPin(14, prvsly::FanPin{}), kName, "GPIO14 stays with the serial port");
  prvsly::test::Check(!prvsly::ScsiLedPin(15, prvsly::FanPin{}), kName, "GPIO15 stays with the serial port");
  const std::optional<unsigned> pin = prvsly::ScsiLedPin(20, prvsly::FanPin{});
  prvsly::test::Check(pin && *pin == 20, kName, "header GPIO20 is separate from the Pi 5 power button's BCM2712 GPIO");
}

/** @brief The fan pin `gpiofanpin` names stays with Circle's CPU throttle. */
void TestFanPinIsReserved() {
  constexpr const char *kName = "fan pin";
  prvsly::test::Check(!prvsly::ScsiLedPin(18, prvsly::FanPin{kHeaderFanPin}), kName, "the configured fan pin is refused");
  const std::optional<unsigned> other = prvsly::ScsiLedPin(19, prvsly::FanPin{kHeaderFanPin});
  prvsly::test::Check(other && *other == 19, kName, "another header pin still drives the LED");
  const std::optional<unsigned> beside = prvsly::ScsiLedPin(18, prvsly::FanPin{kPi5FanConnector});
  prvsly::test::Check(beside && *beside == 18, kName, "a fan off the header leaves every header pin free");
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
  TestFanPinIsReserved();
  return prvsly::test::Finish();
}
