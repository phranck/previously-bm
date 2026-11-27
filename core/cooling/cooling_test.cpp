//
// cooling_test.cpp
//
// Tests of core/cooling: the fan's settings read (fan_policy.hpp), its
// level in both modes at both edges of the hysteresis, the PWM's duty for
// each level, and the settings any core reads (fan_settings.hpp); against
// values worked out by hand.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/cooling/fan_policy.hpp"
#include "core/cooling/fan_settings.hpp"
#include "core/settings/settings.h"
#include "core/testing/check.hpp"

namespace {

using prvsly::FanLevel;
using prvsly::FanMode;
using prvsly::NextFanLevel;
using prvsly::test::Check;

/// The switch-on temperature the level tests use: `PRVSLY_SETTING_FAN_ON_TEMP_DEFAULT`, `60` C.
constexpr int kOnTemp = PRVSLY_SETTING_FAN_ON_TEMP_DEFAULT;
/// The temperature at which the fan slows or stops again: `55` C.
constexpr int kOffTemp = kOnTemp - PRVSLY_FAN_HYSTERESIS_C;
/// The Pi 5 fan's PWM range, as the kernel sets it: `2078`, 41566 ns at 50 MHz.
constexpr unsigned kPi5Range = 2078;
/// `kFanSlowLevel` of `kFanLevelMax` of `kPi5Range`, rounded: 155850 / 255 = 611.2, so `611`.
constexpr unsigned kPi5SlowDuty = 611;
/// A range whose slow duty rounds up: `20`, of which 75 / 255 is 5.88.
constexpr unsigned kRoundingUpRange = 20;
/// The slow duty of `kRoundingUpRange`: `6`.
constexpr unsigned kRoundingUpDuty = 6;

void TestSettings() {
  const char *name = "fan settings";
  Check(prvsly::FanModeFromSetting(PRVSLY_FAN_CONTINUOUS) == FanMode::Continuous, name, "continuous");
  Check(prvsly::FanModeFromSetting(PRVSLY_FAN_INTERVAL) == FanMode::Interval, name, "interval");
  Check(prvsly::FanModeFromSetting(PRVSLY_SETTING_FAN_DEFAULT) == FanMode::Interval, name, "the default is interval");
  Check(prvsly::FanModeFromSetting("") == FanMode::Interval && prvsly::FanModeFromSetting("Continuous") == FanMode::Interval,
        name, "an empty or unknown mode is interval");
  Check(prvsly::FanOnTempFromSetting(PRVSLY_FAN_ON_TEMP_MIN) == PRVSLY_FAN_ON_TEMP_MIN &&
            prvsly::FanOnTempFromSetting(PRVSLY_FAN_ON_TEMP_MAX) == PRVSLY_FAN_ON_TEMP_MAX &&
            prvsly::FanOnTempFromSetting(PRVSLY_FAN_ON_TEMP_MIN + PRVSLY_FAN_ON_TEMP_STEP) ==
                PRVSLY_FAN_ON_TEMP_MIN + PRVSLY_FAN_ON_TEMP_STEP,
        name, "a temperature from 40 to 80 C stays");
  Check(prvsly::FanOnTempFromSetting(PRVSLY_FAN_ON_TEMP_MIN - 1) == PRVSLY_SETTING_FAN_ON_TEMP_DEFAULT &&
            prvsly::FanOnTempFromSetting(PRVSLY_FAN_ON_TEMP_MAX + 1) == PRVSLY_SETTING_FAN_ON_TEMP_DEFAULT &&
            prvsly::FanOnTempFromSetting(-1) == PRVSLY_SETTING_FAN_ON_TEMP_DEFAULT,
        name, "a temperature outside 40 to 80 C is the default, 60 C");
}

void TestInterval() {
  const char *name = "fan interval";
  const FanLevel start = prvsly::FanStartLevel(FanMode::Interval);
  Check(start == FanLevel::Off, name, "off at the start");
  Check(NextFanLevel({FanMode::Interval, kOnTemp}, kOnTemp, start) == FanLevel::Off, name, "at 60 C still off");
  Check(NextFanLevel({FanMode::Interval, kOnTemp}, kOnTemp + 1, start) == FanLevel::Full, name, "above 60 C full");
  Check(NextFanLevel({FanMode::Interval, kOnTemp}, kOffTemp + 1, FanLevel::Full) == FanLevel::Full, name,
        "at 56 C after full: still full");
  Check(NextFanLevel({FanMode::Interval, kOnTemp}, kOffTemp + 1, FanLevel::Off) == FanLevel::Off, name,
        "at 56 C after off: still off");
  Check(NextFanLevel({FanMode::Interval, kOnTemp}, kOffTemp, FanLevel::Full) == FanLevel::Off, name, "at 55 C off");
  Check(NextFanLevel({FanMode::Interval, kOnTemp}, kOffTemp + 1, FanLevel::Slow) == FanLevel::Off, name,
        "slow from continuous mode stops in between");
}

void TestContinuous() {
  const char *name = "fan continuous";
  const FanLevel start = prvsly::FanStartLevel(FanMode::Continuous);
  Check(start == FanLevel::Slow, name, "slow at the start");
  Check(NextFanLevel({FanMode::Continuous, kOnTemp}, kOnTemp, start) == FanLevel::Slow, name, "at 60 C still slow");
  Check(NextFanLevel({FanMode::Continuous, kOnTemp}, kOnTemp + 1, start) == FanLevel::Full, name, "above 60 C full");
  Check(NextFanLevel({FanMode::Continuous, kOnTemp}, kOffTemp + 1, FanLevel::Full) == FanLevel::Full, name,
        "at 56 C after full: still full");
  Check(NextFanLevel({FanMode::Continuous, kOnTemp}, kOffTemp + 1, FanLevel::Slow) == FanLevel::Slow, name,
        "at 56 C after slow: still slow");
  Check(NextFanLevel({FanMode::Continuous, kOnTemp}, kOffTemp, FanLevel::Full) == FanLevel::Slow, name, "at 55 C slow");
  Check(NextFanLevel({FanMode::Continuous, kOnTemp}, kOffTemp + 1, FanLevel::Off) == FanLevel::Slow, name,
        "off from interval mode runs slowly in between");
}

void TestBadOnTemp() {
  const char *name = "fan switch-on temperature";
  Check(NextFanLevel({FanMode::Interval, PRVSLY_FAN_ON_TEMP_MAX + 1}, kOnTemp + 1, FanLevel::Off) == FanLevel::Full,
        name, "above 80 C the default, 60 C, switches on");
  Check(NextFanLevel({FanMode::Interval, PRVSLY_FAN_ON_TEMP_MIN}, PRVSLY_FAN_ON_TEMP_MIN + 1, FanLevel::Off) ==
            FanLevel::Full,
        name, "40 C switches on above 40 C");
}

void TestDuty() {
  const char *name = "fan duty";
  Check(prvsly::FanDuty(FanLevel::Off, kPi5Range) == 0, name, "off is 0");
  Check(prvsly::FanDuty(FanLevel::Full, kPi5Range) == kPi5Range, name, "full is the range");
  Check(prvsly::FanDuty(FanLevel::Slow, kPi5Range) == kPi5SlowDuty, name, "slow is 611 of 2078");
  Check(prvsly::FanDuty(FanLevel::Slow, kRoundingUpRange) == kRoundingUpDuty, name, "slow rounds to the nearest");
  Check(prvsly::FanDuty(FanLevel::Slow, prvsly::kFanLevelMax) == prvsly::kFanSlowLevel, name,
        "slow of 255 is Linux's 75");
  Check(prvsly::FanLevelName(FanLevel::Off) == "off" && prvsly::FanLevelName(FanLevel::Slow) == "slow" &&
            prvsly::FanLevelName(FanLevel::Full) == "full",
        name, "the levels' names in the log");
}

void TestStored() {
  const char *name = "fan stored settings";
  Check(prvsly::StoredFanMode() == prvsly::FanModeFromSetting(PRVSLY_SETTING_FAN_DEFAULT), name,
        "the mode before a store is the setting's default");
  Check(prvsly::StoredFanOnTemp() == PRVSLY_SETTING_FAN_ON_TEMP_DEFAULT, name,
        "the temperature before a store is the setting's default");
  prvsly::SetFanMode(FanMode::Continuous);
  prvsly::SetFanOnTemp(PRVSLY_FAN_ON_TEMP_MAX);
  Check(prvsly::StoredFanMode() == FanMode::Continuous && prvsly::StoredFanOnTemp() == PRVSLY_FAN_ON_TEMP_MAX, name,
        "a store is read back");
  prvsly::SetFanOnTemp(PRVSLY_FAN_ON_TEMP_MAX + PRVSLY_FAN_ON_TEMP_STEP);
  Check(prvsly::StoredFanOnTemp() == PRVSLY_SETTING_FAN_ON_TEMP_DEFAULT, name,
        "a temperature outside 40 to 80 C stores the default");
}

}  // namespace

int main() {
  TestSettings();
  TestInterval();
  TestContinuous();
  TestBadOnTemp();
  TestDuty();
  TestStored();
  return prvsly::test::Finish();
}
