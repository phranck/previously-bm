/**
 * @file fan_settings.hpp
 * @brief The `fan` and `fan_on_temp` settings, as values any core reads.
 *
 * The kernel drives the fan on core 0 while the F12 menu, on the emulator's
 * core, rewrites the settings, so the kernel never reads the settings
 * themselves once the emulator runs. The board stores both here once its
 * settings are read and before the emulator's core starts
 * (`Kernel::StartCard()` in `boards/raspberry-pi/kernel/pi_kernel.cpp`), and
 * the F12 menu stores the one it changes again whenever it changes it. The
 * kernel reads both at each look at the SoC's temperature, every `4` s
 * (`Pi5Fan::Update()` in `boards/raspberry-pi/kernel/pi5_fan.cpp`), so a change takes effect at the next look.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_COOLING_FAN_SETTINGS_HPP_
#define PRVSLY_CORE_COOLING_FAN_SETTINGS_HPP_

#include "core/cooling/fan_policy.hpp"

namespace prvsly {

/**
 * @brief Stores how the fan runs; any core may call it.
 * @param mode The `fan` setting as `FanModeFromSetting()` read it.
 */
void SetFanMode(FanMode mode);

/**
 * @brief How the fan runs; any core may ask.
 * @return What `SetFanMode()` stored last, or `FanMode::Interval`,
 *         `PRVSLY_SETTING_FAN_DEFAULT`, before it was ever called.
 */
[[nodiscard]] FanMode StoredFanMode();

/**
 * @brief Stores the switch-on temperature; any core may call it.
 * @param celsius The `fan_on_temp` setting as `SettingsStore::Integer()`
 *        reads it, any number; `FanOnTempFromSetting()` takes it, so a value
 *        outside `PRVSLY_FAN_ON_TEMP_MIN` to `PRVSLY_FAN_ON_TEMP_MAX` stores
 *        `PRVSLY_SETTING_FAN_ON_TEMP_DEFAULT`.
 */
void SetFanOnTemp(int celsius);

/**
 * @brief The switch-on temperature in whole degrees Celsius; any core may
 *        ask.
 * @return What `SetFanOnTemp()` stored last, from `PRVSLY_FAN_ON_TEMP_MIN`,
 *         `40`, to `PRVSLY_FAN_ON_TEMP_MAX`, `80`; or
 *         `PRVSLY_SETTING_FAN_ON_TEMP_DEFAULT`, `60`, before it was ever
 *         called.
 */
[[nodiscard]] int StoredFanOnTemp();

}  // namespace prvsly

#endif  // PRVSLY_CORE_COOLING_FAN_SETTINGS_HPP_
