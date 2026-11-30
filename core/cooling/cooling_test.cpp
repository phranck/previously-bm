//
// cooling_test.cpp
//
// Tests of core/cooling: the fan's settings read and taken over from the
// older values (fan_policy.hpp), the regulator in both modes, the PWM's
// duty and the log's threshold (fan_regulator.hpp), and the settings any
// core reads (fan_settings.hpp); against values worked out by hand.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/cooling/fan_policy.hpp"
#include "core/cooling/fan_regulator.hpp"
#include "core/cooling/fan_settings.hpp"
#include "core/settings/settings.h"
#include "core/testing/check.hpp"

namespace {

using prvsly::FanLogged;
using prvsly::FanMode;
using prvsly::FanRegulator;
using prvsly::FanSetting;
using prvsly::ReadFanSetting;
using prvsly::test::Check;

/// The Pi 5 fan's PWM range, as the kernel sets it: `2078`, 41566 ns at 50 MHz.
constexpr unsigned kPi5Range = 2078;
/// `kFanLevelMin` of `kFanLevelMax` of `kPi5Range`, rounded: 155850 / 255 = 611.2, so `611`.
constexpr unsigned kPi5MinDuty = 611;
/// A range whose lowest running duty rounds up: `20`, of which 75 / 255 is 5.88.
constexpr unsigned kRoundingUpRange = 20;
/// The lowest running duty of `kRoundingUpRange`: `6`.
constexpr unsigned kRoundingUpDuty = 6;
/// The interval the regulator tests step by: `10` s.
constexpr prvsly::FanSeconds kStepSeconds{10.0};
/// No time since the look before: `0` s, as at the first look.
constexpr prvsly::FanSeconds kNoTime{0.0};
/// The Hold setting the regulator tests use: the factory default, 55 C.
constexpr FanSetting kHold55{};
/// The On/Off setting the regulator tests use: on at 60 C, off at 55 C.
constexpr FanSetting kOnOff60{.mode = FanMode::OnOff};

/** @brief The settings read, with and without values, and the older values taken over. */
void TestReadSettings() {
  const char *name = "fan settings";
  Check(ReadFanSetting({}) == FanSetting{FanMode::Hold, 55, 60, 55}, name, "without settings: Hold at 55 C, on/off 60/55 C");
  Check(ReadFanSetting({.mode = "onoff", .on = "70", .off = "60"}) == FanSetting{FanMode::OnOff, 55, 70, 60}, name,
        "onoff with its temperatures");
  Check(ReadFanSetting({.mode = "hold", .target = "70"}) == FanSetting{FanMode::Hold, 70, 60, 55}, name,
        "hold with its target");
  Check(ReadFanSetting({.mode = "Fast"}).mode == FanMode::Hold && ReadFanSetting({.mode = ""}).mode == FanMode::Hold, name,
        "an unknown or empty mode is Hold");
  Check(ReadFanSetting({.mode = "interval", .on = "65"}) == FanSetting{FanMode::OnOff, 55, 65, 60}, name,
        "interval at N is On/Off at N and N - 5");
  Check(ReadFanSetting({.mode = "continuous", .on = "65"}) == FanSetting{FanMode::Hold, 65, 65, 60}, name,
        "continuous at N is Hold at N");
  Check(ReadFanSetting({.mode = "continuous"}).target_c == 60, name, "continuous without a temperature holds 60 C");
  Check(ReadFanSetting({.mode = "continuous", .target = "50", .on = "65"}).target_c == 50, name,
        "a target set wins over continuous's temperature");
  Check(ReadFanSetting({.mode = "hold", .on = "65"}).target_c == 55, name, "only continuous takes the target from on");
  Check(ReadFanSetting({.target = "39"}).target_c == 55 && ReadFanSetting({.target = "85"}).target_c == 55 &&
            ReadFanSetting({.target = "warm"}).target_c == 55,
        name, "a target outside 40 to 80 C or not a number is 55 C");
  Check(ReadFanSetting({.target = "40"}).target_c == 40 && ReadFanSetting({.target = "80"}).target_c == 80, name,
        "a target of 40 or 80 C stays");
  Check(ReadFanSetting({.on = "90"}) == FanSetting{FanMode::Hold, 55, 60, 55}, name, "an on temperature above 80 C is 60 C");
  Check(ReadFanSetting({.on = "60", .off = "60"}).off_c == 55 && ReadFanSetting({.on = "60", .off = "65"}).off_c == 55,
        name, "an off temperature not below on is on - 5");
  Check(ReadFanSetting({.on = "80", .off = "76"}).off_c == 75 && ReadFanSetting({.on = "60", .off = "34"}).off_c == 55,
        name, "an off temperature outside 35 to 75 C is on - 5");
  Check(ReadFanSetting({.on = "40", .off = "35"}).off_c == 35, name, "off at 35 C below on at 40 C stays");
}

/** @brief The values the Cooling panel writes for each mode. */
void TestModeValues() {
  const char *name = "fan mode values";
  Check(std::string_view{prvsly::FanModeValue(FanMode::Hold)} == PRVSLY_FAN_HOLD, name, "Hold writes hold");
  Check(std::string_view{prvsly::FanModeValue(FanMode::OnOff)} == PRVSLY_FAN_ON_OFF, name, "On/Off writes onoff");
  Check(ReadFanSetting({.mode = prvsly::FanModeValue(FanMode::OnOff)}).mode == FanMode::OnOff, name,
        "what On/Off writes reads back");
}

/** @brief Hold: the proportional part, the floor and the ceiling. */
void TestHoldProportional() {
  const char *name = "fan hold";
  Check(prvsly::FanStartLevel(FanMode::Hold) == prvsly::kFanLevelMin, name, "starts at the lowest running level");
  Check(FanRegulator{}.Step(kHold55, 55.0, kNoTime) == 75, name, "at the target: the lowest running level");
  Check(FanRegulator{}.Step(kHold55, 60.0, kNoTime) == 175, name, "5 K above: 75 + 5 * 20");
  Check(FanRegulator{}.Step(kHold55, 55.5, kNoTime) == 85, name, "0.5 K above: 75 + 10");
  Check(FanRegulator{}.Step(kHold55, 70.0, kNoTime) == 255, name, "15 K above: full");
  Check(FanRegulator{}.Step(kHold55, 40.0, kNoTime) == 75, name, "far below: never below the lowest running level");
}

/** @brief Hold: the integral part, and that it doesn't wind up. */
void TestHoldIntegral() {
  const char *name = "fan hold integral";
  FanRegulator regulator;
  Check(regulator.Step(kHold55, 56.0, kNoTime) == 95, name, "1 K above: 75 + 20");
  Check(regulator.Step(kHold55, 56.0, kStepSeconds) == 97, name, "10 s later: 2 more from 0.2 per K and second");
  Check(regulator.Step(kHold55, 56.0, kStepSeconds) == 99, name, "10 s more: 2 more again");
  Check(regulator.Step(kHold55, 55.0, kStepSeconds) == 79, name, "back at the target: the integral's 4 stay");

  FanRegulator hot;
  for (int step = 0; step < 20; ++step) {
    (void)hot.Step(kHold55, 70.0, kStepSeconds);
  }
  Check(hot.Step(kHold55, 55.0, kStepSeconds) == 75, name, "after 200 s at full speed: no wound-up integral");

  FanRegulator cold;
  for (int step = 0; step < 20; ++step) {
    (void)cold.Step(kHold55, 45.0, kStepSeconds);
  }
  Check(cold.Step(kHold55, 56.0, kNoTime) == 95, name, "after 200 s below the target: no negative integral");
}

/** @brief On/Off: on at the switch-on temperature, off at the switch-off one, as it was in between. */
void TestOnOff() {
  const char *name = "fan on/off";
  Check(prvsly::FanStartLevel(FanMode::OnOff) == prvsly::kFanLevelOff, name, "starts off");
  FanRegulator regulator;
  Check(regulator.Step(kOnOff60, 59.9, kStepSeconds) == 0, name, "below 60 C: off");
  Check(regulator.Step(kOnOff60, 60.0, kStepSeconds) == 255, name, "at 60 C: full");
  Check(regulator.Step(kOnOff60, 55.1, kStepSeconds) == 255, name, "at 55.1 C after full: still full");
  Check(regulator.Step(kOnOff60, 55.0, kStepSeconds) == 0, name, "at 55 C: off");
  Check(regulator.Step(kOnOff60, 59.0, kStepSeconds) == 0, name, "at 59 C after off: still off");
}

/** @brief A change of mode starts the new mode afresh. */
void TestModeChange() {
  const char *name = "fan mode change";
  FanRegulator regulator;
  Check(regulator.Step(kHold55, 57.0, kNoTime) == 115, name, "Hold 2 K above: 75 + 40");
  Check(regulator.Step(kHold55, 57.0, kStepSeconds) == 119, name, "10 s later: 4 more from the integral");
  Check(regulator.Step(kOnOff60, 57.0, kStepSeconds) == 0, name, "On/Off in between after Hold: off");
  Check(regulator.Step(kOnOff60, 61.0, kStepSeconds) == 255, name, "On/Off above on: full");
  Check(regulator.Step(kHold55, 55.0, kStepSeconds) == 75, name, "Hold again at the target: no integral from before");
}

/** @brief The PWM's duty and the share for each level. */
void TestDuty() {
  const char *name = "fan duty";
  Check(prvsly::FanDuty(prvsly::kFanLevelOff, kPi5Range) == 0, name, "off is 0");
  Check(prvsly::FanDuty(prvsly::kFanLevelMax, kPi5Range) == kPi5Range, name, "full is the range");
  Check(prvsly::FanDuty(prvsly::kFanLevelMin, kPi5Range) == kPi5MinDuty, name, "the lowest running level is 611 of 2078");
  Check(prvsly::FanDuty(prvsly::kFanLevelMin, kRoundingUpRange) == kRoundingUpDuty, name, "rounds to the nearest");
  Check(prvsly::FanPercent(prvsly::kFanLevelOff) == 0 && prvsly::FanPercent(prvsly::kFanLevelMax) == 100 &&
            prvsly::FanPercent(prvsly::kFanLevelMin) == 29 && prvsly::FanPercent(128) == 50,
        name, "the shares: 0, 100, 29 and 50 %");
}

/** @brief The log's threshold: a changed setting or 5 percentage points. */
void TestLogging() {
  const char *name = "fan logging";
  const FanLogged last{kHold55, 40};
  Check(prvsly::FanWorthLogging(std::nullopt, last), name, "the first look is logged");
  Check(!prvsly::FanWorthLogging(last, FanLogged{kHold55, 44}) && !prvsly::FanWorthLogging(last, FanLogged{kHold55, 36}),
        name, "4 points either way are not");
  Check(prvsly::FanWorthLogging(last, FanLogged{kHold55, 45}) && prvsly::FanWorthLogging(last, FanLogged{kHold55, 35}),
        name, "5 points either way are");
  Check(prvsly::FanWorthLogging(last, FanLogged{FanSetting{.target_c = 60}, 40}), name, "a new target is");
  Check(prvsly::FanWorthLogging(last, FanLogged{kOnOff60, 40}), name, "a new mode is");
}

/** @brief The settings any core reads. */
void TestStored() {
  const char *name = "fan stored settings";
  Check(prvsly::StoredFanSetting() == ReadFanSetting({}), name, "before a store: the settings' defaults");
  const FanSetting setting{FanMode::OnOff, 70, 75, 65};
  prvsly::StoreFanSetting(setting);
  Check(prvsly::StoredFanSetting() == setting, name, "a store is read back");
}

}  // namespace

int main() {
  TestReadSettings();
  TestModeValues();
  TestHoldProportional();
  TestHoldIntegral();
  TestOnOff();
  TestModeChange();
  TestDuty();
  TestLogging();
  TestStored();
  return prvsly::test::Finish();
}
