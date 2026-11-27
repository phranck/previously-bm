/**
 * @file fan_policy.hpp
 * @brief How fast the fan on a board's fan connector runs, from the SoC's
 *        temperature and the `fan` and `fan_on_temp` settings.
 *
 * The Pi's kernel looks at the SoC's temperature every `4` s on a board with
 * a fan connector (`prvsly_fan_connector()` in `host/system.h`), asks
 * `NextFanLevel()` for the fan's level and drives the fan with
 * `FanDuty()` (`Pi5Fan::Update()` in
 * `boards/raspberry-pi/kernel/pi5_fan.cpp`). The levels and the duty
 * follow Raspberry Pi's Linux, whose device tree gives the Pi 5's fan the
 * cooling levels `0`, `75`, `125`, `175` and `250` of `255`
 * (`arch/arm64/boot/dts/broadcom/bcm2712-rpi-5-b.dts:390` to `:400` of
 * `rpi-6.12.y`, as issue #258 lists it).
 *
 * Pure computation, so the host tests (`core/cooling/cooling_test.cpp`)
 * cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_COOLING_FAN_POLICY_HPP_
#define PRVSLY_CORE_COOLING_FAN_POLICY_HPP_

#include "core/settings/settings.h"

#include <string_view>

namespace prvsly {

/** @brief How the fan runs, the `fan` setting (`PRVSLY_SETTING_FAN`). */
enum class FanMode {
  /// In bursts, `PRVSLY_FAN_INTERVAL`, the default: at full speed above the
  /// switch-on temperature, stopped at or below it less
  /// `PRVSLY_FAN_HYSTERESIS_C`, and as it was in between.
  Interval,
  /// All the time, `PRVSLY_FAN_CONTINUOUS`: at full speed above the
  /// switch-on temperature, slowly at or below it less
  /// `PRVSLY_FAN_HYSTERESIS_C`, and as it was in between.
  Continuous,
};

/** @brief How fast the fan runs. */
enum class FanLevel {
  Off,   ///< Stopped: a duty of `0`.
  Slow,  ///< Linux's lowest cooling level, `kFanSlowLevel` of `kFanLevelMax`.
  Full,  ///< At full speed: the whole of the PWM's range.
};

/// The slow level's share of the range, in Linux's cooling levels: `75`,
/// the lowest level above `0` that Raspberry Pi's Linux gives the Pi 5's fan
/// (see above), about 29 % of the range.
inline constexpr unsigned kFanSlowLevel = 75;
/// The level that stands for the whole range: `255`, against which the
/// device tree's cooling levels count.
inline constexpr unsigned kFanLevelMax = 255;

/**
 * @brief Reads the `fan` setting.
 * @param text The setting's value: `PRVSLY_FAN_CONTINUOUS`, `"continuous"`,
 *        gives `FanMode::Continuous`; every other text, `PRVSLY_FAN_INTERVAL`,
 *        an empty one and one the reader doesn't know among them, gives
 *        `FanMode::Interval`, `PRVSLY_SETTING_FAN_DEFAULT`.
 * @return The mode.
 */
[[nodiscard]] FanMode FanModeFromSetting(std::string_view text);

/**
 * @brief Reads the `fan_on_temp` setting.
 * @param celsius The setting as a whole number of degrees Celsius, as
 *        `SettingsStore::Integer()` reads it; any number.
 * @return @p celsius where it is from `PRVSLY_FAN_ON_TEMP_MIN`, `40`, to
 *         `PRVSLY_FAN_ON_TEMP_MAX`, `80`; `PRVSLY_SETTING_FAN_ON_TEMP_DEFAULT`,
 *         `60`, for any other.
 */
[[nodiscard]] int FanOnTempFromSetting(int celsius);

/**
 * @brief The fan's level before the first look at the temperature.
 * @param mode How the fan runs.
 * @return `FanLevel::Off` for `FanMode::Interval`, `FanLevel::Slow` for
 *         `FanMode::Continuous`.
 */
[[nodiscard]] FanLevel FanStartLevel(FanMode mode);

/**
 * @brief The two settings a look at the temperature goes by, together, so
 *        the switch-on temperature and the SoC's temperature can't trade
 *        places in a call.
 */
struct FanSetting {
  /// How the fan runs, the `fan` setting; `FanMode::Interval`,
  /// `PRVSLY_SETTING_FAN_DEFAULT`, unless set.
  FanMode mode = FanMode::Interval;
  /// The `fan_on_temp` setting in whole degrees Celsius as
  /// `SettingsStore::Integer()` reads it, any number, which
  /// `FanOnTempFromSetting()` takes; `PRVSLY_SETTING_FAN_ON_TEMP_DEFAULT`,
  /// `60`, unless set.
  int on_temp_c = PRVSLY_SETTING_FAN_ON_TEMP_DEFAULT;
};

/**
 * @brief The fan's level after one look at the SoC's temperature.
 *
 * Above the switch-on temperature the fan runs at full speed. At or below it
 * less `PRVSLY_FAN_HYSTERESIS_C`, `5` C, it runs at the mode's low level,
 * `FanStartLevel()`. In between it stays at full speed where it ran at full
 * speed, and at the mode's low level otherwise, so a fan that ran slowly in
 * `FanMode::Continuous` stops there once the mode becomes `FanMode::Interval`.
 *
 * @param setting How the fan runs and its switch-on temperature.
 * @param temperature_c The SoC's temperature in whole degrees Celsius, as
 *        `CCPUThrottle::GetTemperature()` gives it; any number.
 * @param previous The level before this look, `FanStartLevel()` at the
 *        first.
 * @return The new level.
 */
[[nodiscard]] FanLevel NextFanLevel(const FanSetting &setting, int temperature_c, FanLevel previous);

/**
 * @brief The PWM's duty for a level.
 * @param level The fan's level.
 * @param range The PWM's range, the duty of a fan at full speed; any number.
 * @return `0` for `FanLevel::Off`; @p range for `FanLevel::Full`; for
 *         `FanLevel::Slow`, `kFanSlowLevel` of `kFanLevelMax` of @p range,
 *         rounded to the nearest whole number, `611` of a range of `2078`.
 */
[[nodiscard]] unsigned FanDuty(FanLevel level, unsigned range);

/**
 * @brief The level's name in the log.
 * @param level The fan's level.
 * @return `"off"`, `"slow"` or `"full"`.
 */
[[nodiscard]] std::string_view FanLevelName(FanLevel level);

}  // namespace prvsly

#endif  // PRVSLY_CORE_COOLING_FAN_POLICY_HPP_
