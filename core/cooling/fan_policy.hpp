/**
 * @file fan_policy.hpp
 * @brief The settings of the fan on a board's fan connector: how it runs and
 *        at which temperatures, read from the `fan`, `fan_target`,
 *        `fan_on_temp` and `fan_off_temp` settings.
 *
 * The Pi's kernel reads them as it starts (`Kernel::StartCard()` in
 * `boards/raspberry-pi/kernel/pi_kernel.cpp`) and the Control Board as it opens
 * and on each change in its Cooling panel (`interface/f12/front/menu_front.cpp`).
 * Both read through `ReadFanSetting()`, which also takes over the values the
 * Cooling panel wrote before it had two modes, `PRVSLY_FAN_INTERVAL` and
 * `PRVSLY_FAN_CONTINUOUS`. `core/cooling/fan_regulator.hpp` sets the fan's
 * speed by what was read.
 *
 * Pure computation, so the host tests (`core/cooling/cooling_test.cpp`)
 * cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_COOLING_FAN_POLICY_HPP_
#define PRVSLY_CORE_COOLING_FAN_POLICY_HPP_

#include "core/settings/settings.h"

#include <cstdint>
#include <string_view>

namespace prvsly {

/** @brief How the fan runs, the `fan` setting (`PRVSLY_SETTING_FAN`). */
enum class FanMode : std::uint8_t {
  /// Hold a temperature, `PRVSLY_FAN_HOLD`, the default: the fan always runs,
  /// at the speed `FanRegulator` finds holds `FanSetting::target_c`.
  Hold,
  /// On and off, `PRVSLY_FAN_ON_OFF`: the fan runs at full speed from
  /// `FanSetting::on_c`, stops at `FanSetting::off_c`, and stays as it was in
  /// between.
  OnOff,
};

/**
 * @brief The fan's four settings, read and checked, together, so no
 *        temperature can take another's place in a call.
 *
 * `ReadFanSetting()` makes one from the settings, and makes sure each
 * temperature is in its range and `off_c` is below `on_c`.
 */
struct FanSetting {
  /// How the fan runs: `FanMode::Hold`, `PRVSLY_SETTING_FAN_DEFAULT`, unless set.
  FanMode mode = FanMode::Hold;
  /// The temperature `FanMode::Hold` holds, in whole degrees Celsius,
  /// `PRVSLY_FAN_TEMP_MIN` to `PRVSLY_FAN_TEMP_MAX`:
  /// `PRVSLY_SETTING_FAN_TARGET_DEFAULT`, `55`, unless set.
  int target_c = PRVSLY_SETTING_FAN_TARGET_DEFAULT;
  /// The temperature `FanMode::OnOff` switches the fan on at, in whole degrees
  /// Celsius, `PRVSLY_FAN_TEMP_MIN` to `PRVSLY_FAN_TEMP_MAX`:
  /// `PRVSLY_SETTING_FAN_ON_TEMP_DEFAULT`, `60`, unless set.
  int on_c = PRVSLY_SETTING_FAN_ON_TEMP_DEFAULT;
  /// The temperature `FanMode::OnOff` switches the fan off at, in whole
  /// degrees Celsius, `PRVSLY_FAN_OFF_TEMP_MIN` to `PRVSLY_FAN_OFF_TEMP_MAX`
  /// and below `on_c`: `on_c` less `PRVSLY_FAN_HYSTERESIS_C`, `55`, unless set.
  int off_c = PRVSLY_SETTING_FAN_ON_TEMP_DEFAULT - PRVSLY_FAN_HYSTERESIS_C;

  /**
   * @brief Whether two settings are the same in every field.
   * @param other The other setting.
   * @return `true` where mode and all three temperatures agree.
   */
  [[nodiscard]] constexpr bool operator==(const FanSetting &other) const = default;
};

/**
 * @brief The fan's settings as text, as a settings file or the command line
 *        holds them, each `nullptr` where it isn't set.
 */
struct FanSettingTexts {
  /// The `fan` setting (`PRVSLY_SETTING_FAN`); `nullptr` unless set.
  const char *mode = nullptr;
  /// The `fan_target` setting (`PRVSLY_SETTING_FAN_TARGET`); `nullptr` unless set.
  const char *target = nullptr;
  /// The `fan_on_temp` setting (`PRVSLY_SETTING_FAN_ON_TEMP`); `nullptr` unless set.
  const char *on = nullptr;
  /// The `fan_off_temp` setting (`PRVSLY_SETTING_FAN_OFF_TEMP`); `nullptr` unless set.
  const char *off = nullptr;
};

/**
 * @brief Reads the fan's settings, and takes over the older values.
 *
 * - `mode`: `PRVSLY_FAN_ON_OFF` and the older `PRVSLY_FAN_INTERVAL` give
 *   `FanMode::OnOff`; every other text, `PRVSLY_FAN_HOLD` and the older
 *   `PRVSLY_FAN_CONTINUOUS` among them, and none give `FanMode::Hold`.
 * - `on`: a whole number from `PRVSLY_FAN_TEMP_MIN` to `PRVSLY_FAN_TEMP_MAX`
 *   stays; anything else is `PRVSLY_SETTING_FAN_ON_TEMP_DEFAULT`.
 * - `target`: the same range; anything else is the switch-on temperature where
 *   `mode` is `PRVSLY_FAN_CONTINUOUS`, which held it, and
 *   `PRVSLY_SETTING_FAN_TARGET_DEFAULT` otherwise.
 * - `off`: a whole number from `PRVSLY_FAN_OFF_TEMP_MIN` to
 *   `PRVSLY_FAN_OFF_TEMP_MAX` below the switch-on temperature stays; anything
 *   else is the switch-on temperature less `PRVSLY_FAN_HYSTERESIS_C`, where
 *   the older `PRVSLY_FAN_INTERVAL` switched the fan off.
 *
 * @param texts The four settings as text, each `nullptr` where not set.
 * @return The setting, every temperature in its range and `off_c` below `on_c`.
 */
[[nodiscard]] FanSetting ReadFanSetting(const FanSettingTexts &texts);

/**
 * @brief The `fan` setting's value for a mode, as the Cooling panel writes it.
 * @param mode How the fan runs.
 * @return `PRVSLY_FAN_HOLD` for `FanMode::Hold`, `PRVSLY_FAN_ON_OFF` for
 *         `FanMode::OnOff`.
 */
[[nodiscard]] const char *FanModeValue(FanMode mode);

}  // namespace prvsly

#endif  // PRVSLY_CORE_COOLING_FAN_POLICY_HPP_
