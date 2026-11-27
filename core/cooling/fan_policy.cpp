/**
 * @file fan_policy.cpp
 * @brief How fast the fan runs: see `fan_policy.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/cooling/fan_policy.hpp"

#include "core/settings/settings.h"

#include <cstdint>

namespace prvsly {

namespace {

/// The name of `FanLevel::Off` in the log: `"off"`.
constexpr std::string_view kOffName = "off";
/// The name of `FanLevel::Slow` in the log: `"slow"`.
constexpr std::string_view kSlowName = "slow";
/// The name of `FanLevel::Full` in the log: `"full"`.
constexpr std::string_view kFullName = "full";

}  // namespace

FanMode FanModeFromSetting(std::string_view text) {
  return text == PRVSLY_FAN_CONTINUOUS ? FanMode::Continuous : FanMode::Interval;
}

int FanOnTempFromSetting(int celsius) {
  if (celsius < PRVSLY_FAN_ON_TEMP_MIN || celsius > PRVSLY_FAN_ON_TEMP_MAX) {
    return PRVSLY_SETTING_FAN_ON_TEMP_DEFAULT;
  }
  return celsius;
}

FanLevel FanStartLevel(FanMode mode) { return mode == FanMode::Continuous ? FanLevel::Slow : FanLevel::Off; }

FanLevel NextFanLevel(const FanSetting &setting, int temperature_c, FanLevel previous) {
  const int on_temp = FanOnTempFromSetting(setting.on_temp_c);
  if (temperature_c > on_temp) {
    return FanLevel::Full;
  }
  if (temperature_c <= on_temp - PRVSLY_FAN_HYSTERESIS_C || previous != FanLevel::Full) {
    return FanStartLevel(setting.mode);
  }
  return FanLevel::Full;
}

unsigned FanDuty(FanLevel level, unsigned range) {
  switch (level) {
  case FanLevel::Off:
    return 0;
  case FanLevel::Slow: {
    // Rounded to the nearest: half the divisor added before the division.
    const std::uint64_t scaled = std::uint64_t{range} * kFanSlowLevel + kFanLevelMax / 2;
    return static_cast<unsigned>(scaled / kFanLevelMax);
  }
  case FanLevel::Full:
    break;
  }
  return range;
}

std::string_view FanLevelName(FanLevel level) {
  switch (level) {
  case FanLevel::Off:
    return kOffName;
  case FanLevel::Slow:
    return kSlowName;
  case FanLevel::Full:
    break;
  }
  return kFullName;
}

}  // namespace prvsly
