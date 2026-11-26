/**
 * @file fan_settings.cpp
 * @brief The fan's settings as values any core reads: see
 *        `fan_settings.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/cooling/fan_settings.hpp"

#include "core/settings/settings.h"

#include <atomic>

namespace {

/// How the fan runs: `FanMode::Interval`, `PRVSLY_SETTING_FAN_DEFAULT`, until
/// `prvsly::SetFanMode()` stores the setting. One core stores it while
/// another loads it, so it is atomic.
std::atomic<prvsly::FanMode> s_FanMode{prvsly::FanMode::Interval};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one setting every core shares, see above
/// The switch-on temperature in whole degrees Celsius:
/// `PRVSLY_SETTING_FAN_ON_TEMP_DEFAULT`, `60`, until `prvsly::SetFanOnTemp()`
/// stores the setting. One core stores it while another loads it, so it is
/// atomic.
std::atomic<int> s_FanOnTemp{PRVSLY_SETTING_FAN_ON_TEMP_DEFAULT};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one setting every core shares, see above

}  // namespace

namespace prvsly {

void SetFanMode(FanMode mode) { s_FanMode.store(mode, std::memory_order_release); }

FanMode StoredFanMode() { return s_FanMode.load(std::memory_order_acquire); }

void SetFanOnTemp(int celsius) { s_FanOnTemp.store(FanOnTempFromSetting(celsius), std::memory_order_release); }

int StoredFanOnTemp() { return s_FanOnTemp.load(std::memory_order_acquire); }

}  // namespace prvsly
