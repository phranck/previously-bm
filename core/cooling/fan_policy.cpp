/**
 * @file fan_policy.cpp
 * @brief The fan's settings read: see `fan_policy.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/cooling/fan_policy.hpp"

#include "core/settings/settings.h"
#include "core/settings/settings_table.hpp"

namespace prvsly {

namespace {

/**
 * @brief A temperature setting, where it is a whole number in a range.
 * @param text The setting; `nullptr` where it isn't set.
 * @param lowest The lowest it may be, in degrees Celsius.
 * @param highest The highest it may be, in degrees Celsius.
 * @param fallback What it is otherwise; any number.
 * @return The number from @p lowest to @p highest, or @p fallback.
 */
int TemperatureFromSetting(const char *text, int lowest, int highest, int fallback) {
  const int celsius = ParseSettingInteger(text, fallback);
  return celsius >= lowest && celsius <= highest ? celsius : fallback;
}

/**
 * @brief Reads the `fan` setting.
 * @param text The setting; `nullptr` where it isn't set.
 * @return `FanMode::OnOff` for `PRVSLY_FAN_ON_OFF` and `PRVSLY_FAN_INTERVAL`,
 *         `FanMode::Hold` for any other text and for none.
 */
FanMode ModeFromSetting(const char *text) {
  if (text == nullptr) {
    return FanMode::Hold;
  }
  const std::string_view mode{text};
  return mode == PRVSLY_FAN_ON_OFF || mode == PRVSLY_FAN_INTERVAL ? FanMode::OnOff : FanMode::Hold;
}

}  // namespace

FanSetting ReadFanSetting(const FanSettingTexts &texts) {
  FanSetting setting;
  setting.mode = ModeFromSetting(texts.mode);
  setting.on_c = TemperatureFromSetting(texts.on, PRVSLY_FAN_TEMP_MIN, PRVSLY_FAN_TEMP_MAX,
                                        PRVSLY_SETTING_FAN_ON_TEMP_DEFAULT);
  // The older `continuous` held the switch-on temperature, so it stays the
  // target until the Cooling panel writes one.
  const bool continuous = texts.mode != nullptr && std::string_view{texts.mode} == PRVSLY_FAN_CONTINUOUS;
  setting.target_c = TemperatureFromSetting(texts.target, PRVSLY_FAN_TEMP_MIN, PRVSLY_FAN_TEMP_MAX,
                                            continuous ? setting.on_c : PRVSLY_SETTING_FAN_TARGET_DEFAULT);
  const int below_on = setting.on_c - PRVSLY_FAN_HYSTERESIS_C;
  const int off = TemperatureFromSetting(texts.off, PRVSLY_FAN_OFF_TEMP_MIN, PRVSLY_FAN_OFF_TEMP_MAX, below_on);
  setting.off_c = off < setting.on_c ? off : below_on;
  return setting;
}

const char *FanModeValue(FanMode mode) { return mode == FanMode::OnOff ? PRVSLY_FAN_ON_OFF : PRVSLY_FAN_HOLD; }

}  // namespace prvsly
