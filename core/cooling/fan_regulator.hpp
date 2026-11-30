/**
 * @file fan_regulator.hpp
 * @brief How fast the fan on a board's fan connector runs, from the SoC's
 *        temperature and the fan's settings (`fan_policy.hpp`).
 *
 * The Pi's kernel looks at the SoC's temperature every `2` s on a board with
 * a fan connector (`prvsly_fan_connector()` in `host/system.h`), asks
 * `FanRegulator::Step()` for the fan's level and drives the fan with
 * `FanDuty()` (`Pi5Fan::Update()` in `boards/raspberry-pi/kernel/pi5_fan.cpp`).
 * The levels follow Raspberry Pi's Linux, whose device tree gives the Pi 5's
 * fan the cooling levels `0`, `75`, `125`, `175` and `250` of `255`
 * (`arch/arm64/boot/dts/broadcom/bcm2712-rpi-5-b.dts:390` to `:400` of
 * `rpi-6.12.y`, as issue #258 lists it); `75`, the lowest above `0`, is the
 * slowest the fan runs in `FanMode::Hold`.
 *
 * Pure computation, so the host tests (`core/cooling/cooling_test.cpp`)
 * cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_COOLING_FAN_REGULATOR_HPP_
#define PRVSLY_CORE_COOLING_FAN_REGULATOR_HPP_

#include "core/cooling/fan_policy.hpp"

#include <chrono>
#include <optional>

namespace prvsly {

/// The level of a stopped fan: `0`, a duty of `0`.
inline constexpr int kFanLevelOff = 0;
/// The slowest the fan runs in `FanMode::Hold`: `75`, the lowest cooling level
/// above `0` Raspberry Pi's Linux gives the Pi 5's fan (see above), about
/// 29 % of the range.
inline constexpr int kFanLevelMin = 75;
/// The level of a fan at full speed: `255`, against which the device tree's
/// cooling levels count, the whole of the PWM's range.
inline constexpr int kFanLevelMax = 255;
/// How many levels `FanMode::Hold` adds for each kelvin above the target, the
/// proportional gain: `20`. 5 K above the target takes the fan from
/// `kFanLevelMin` to about two thirds of full speed, and the SoC's reading,
/// which moves by a few tenths of a kelvin between looks, moves the fan by a
/// few levels only.
inline constexpr double kFanLevelsPerKelvin = 20.0;
/// How many levels `FanMode::Hold` adds for each kelvin above the target and
/// each second it stays there, the integral gain: `0.2`, so a lasting kelvin
/// adds as much as the proportional gain in `100` s, longer than the SoC with
/// its heat sink takes to follow a change of the fan's speed.
inline constexpr double kFanLevelsPerKelvinSecond = 0.2;

/// A time between two looks at the temperature, in seconds, as a type of
/// its own so that no caller passes a temperature for it.
using FanSeconds = std::chrono::duration<double>;

/**
 * @brief The fan's level before the first look at the temperature.
 * @param mode How the fan runs.
 * @return `kFanLevelMin` for `FanMode::Hold`, which always runs;
 *         `kFanLevelOff` for `FanMode::OnOff`.
 */
[[nodiscard]] int FanStartLevel(FanMode mode);

/**
 * @brief The fan's speed, from one look at the SoC's temperature to the next.
 *
 * In `FanMode::Hold` it is a PI controller on the level: `kFanLevelMin`, plus
 * `kFanLevelsPerKelvin` for each kelvin above the target, plus the integral of
 * `kFanLevelsPerKelvinSecond` over each kelvin and second above it, limited to
 * `kFanLevelMin` to `kFanLevelMax`. The integral grows only where the level
 * is not at the limit it pushes towards, and never below `0`, so a long time
 * at full speed or below the target leaves nothing to unwind. In
 * `FanMode::OnOff` the level is `kFanLevelMax` from the switch-on temperature,
 * `kFanLevelOff` at the switch-off temperature and below, and stays in
 * between. A change of mode starts the new mode afresh: no integral, and in
 * `FanMode::OnOff` off in between.
 */
class FanRegulator {
public:
  /**
   * @brief The fan's level after one look at the SoC's temperature.
   * @param setting How the fan runs and at which temperatures.
   * @param temperature_c The SoC's temperature in degrees Celsius; any number.
   * @param elapsed The time since the look before, `0` s at the first; a
   *        negative one counts as `0` s.
   * @return The level, `kFanLevelOff` to `kFanLevelMax`.
   */
  [[nodiscard]] int Step(const FanSetting &setting, double temperature_c, FanSeconds elapsed);

private:
  /**
   * @brief One look in `FanMode::Hold`.
   * @param target_c The temperature to hold, in degrees Celsius.
   * @param temperature_c The SoC's temperature in degrees Celsius.
   * @param elapsed The time since the look before, from `0` s.
   * @return The level, `kFanLevelMin` to `kFanLevelMax`.
   */
  [[nodiscard]] int HoldStep(int target_c, double temperature_c, FanSeconds elapsed);

  /**
   * @brief One look in `FanMode::OnOff`.
   * @param setting The switch-on and switch-off temperatures.
   * @param temperature_c The SoC's temperature in degrees Celsius.
   * @return `kFanLevelMax` or `kFanLevelOff`.
   */
  [[nodiscard]] int OnOffStep(const FanSetting &setting, double temperature_c) const;

  /// The integral part of `FanMode::Hold`, in levels: `0` at the start and
  /// after a look in `FanMode::OnOff`, then from `0` to `kFanLevelMax` less
  /// `kFanLevelMin`.
  double m_Integral = 0.0;
  /// The mode of the look before: none before the first.
  std::optional<FanMode> m_Mode;
  /// The level of the look before: `kFanLevelOff` before the first.
  int m_Level = kFanLevelOff;
};

/**
 * @brief The PWM's duty for a level.
 * @param level The fan's level, `kFanLevelOff` to `kFanLevelMax`; one outside
 *        is taken as the nearer end.
 * @param range The PWM's range, the duty of a fan at full speed; any number.
 * @return @p level of `kFanLevelMax` of @p range, rounded to the nearest whole
 *         number: `0` for `kFanLevelOff`, @p range for `kFanLevelMax`, `611`
 *         of a range of `2078` for `kFanLevelMin`.
 */
[[nodiscard]] unsigned FanDuty(int level, unsigned range);

/**
 * @brief A level as a share of full speed, for the log.
 * @param level The fan's level, `kFanLevelOff` to `kFanLevelMax`; one outside
 *        is taken as the nearer end.
 * @return The share in whole percent, `0` to `100`, rounded down.
 */
[[nodiscard]] int FanPercent(int level);

/// How many percentage points the fan's speed moves before the log says so
/// again: `5`, so a fan holding a temperature, which moves by a few levels at
/// most looks, logs only a real change.
inline constexpr int kFanLoggedPercentStep = 5;

/** @brief What the log last said about the fan. */
struct FanLogged {
  /// The settings it ran by: the factory's until the first line.
  FanSetting setting;
  /// Its speed in whole percent of full speed, `0` to `100`: `0` until the first line.
  int percent = 0;
};

/**
 * @brief Whether a look at the temperature is worth a line in the log.
 * @param last What the last line said; none before the first.
 * @param now The settings and speed of this look.
 * @return `true` for the first look, for changed settings, and for a speed
 *         `kFanLoggedPercentStep` or more percentage points from the last
 *         line's; `false` otherwise.
 */
[[nodiscard]] bool FanWorthLogging(const std::optional<FanLogged> &last, const FanLogged &now);

}  // namespace prvsly

#endif  // PRVSLY_CORE_COOLING_FAN_REGULATOR_HPP_
