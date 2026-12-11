/**
 * @file pi5_fan.hpp
 * @brief The fan on the fan connector of the Pi 5 and the Compute Module 5,
 *        at the speed `core/cooling` gives it.
 *
 * The connector's PWM line is GPIO `45` of the RP1, its PWM1's fourth
 * channel in alternate function 0. Raspberry Pi's Linux drives it at a
 * period of 41566 ns with the output inverted, so a duty of `0` stops the
 * fan and the whole range runs it at full speed.
 *
 * Sources: Raspberry Pi's Linux `rpi-6.12.y`,
 * `arch/arm64/boot/dts/broadcom/bcm2712-rpi-5-b.dts:390` to `:400` (the fan
 * is `pwms = <&rp1_pwm1 3 41566 PWM_POLARITY_INVERTED>`), `rp1.dtsi:407` to
 * `:415` (PWM1 at 50 MHz) and `drivers/pinctrl/pinctrl-rp1.c:527` (`pwm1` is
 * GPIO `45`'s function 0); Circle, `include/circle/pwmoutput-rp1.h:33` to
 * `:55` (`CPWMOutput`, `PWM_CHANNEL1` to `PWM_CHANNEL4`) and
 * `lib/pwmoutput-rp1.cpp:78` and `:84` (device `1` is PWM1). Issue #258
 * lists each.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_KERNEL_PI5_FAN_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_KERNEL_PI5_FAN_HPP_

// The RP1's PWM, which the Pi 4 lacks.
#if RASPPI >= 5

#include "boards/raspberry-pi/circle/clock.hpp"
#include "core/cooling/fan_regulator.hpp"

#include <circle/gpiopin.h>
#include <circle/pwmoutput.h>

#include <chrono>
#include <optional>

namespace prvsly {

/// The fan connector's PWM pin: GPIO `45` of the RP1, which Circle's
/// `doc/cmdline.txt` also names for `gpiofanpin`.
inline constexpr unsigned kFanConnectorGpio = 45;

/**
 * @brief The fan on the board's fan connector; core 0 only.
 *
 * Constructing it touches no hardware. `Start()` takes the pin and the PWM
 * on a board with the connector (`prvsly_fan_connector()`), and does nothing
 * on any other, the Pi 500 among them, so nothing there drives GPIO `45`.
 */
class Pi5Fan {
public:
  /**
   * @brief Hands GPIO `45` to the PWM and starts it, with the fan at the
   *        stored mode's start level (`FanStartLevel()`): at the lowest
   *        running level in `FanMode::Hold`, stopped in `FanMode::OnOff`.
   *
   * Without a fan connector it does nothing. A PWM that does not start is
   * logged as a warning, `"Fan: the PWM does not start"`, and the fan then
   * stays as the firmware left it.
   *
   * @return `true` once the PWM drives the fan; `false` without a fan
   *         connector or when the PWM does not start.
   */
  bool Start();

  /**
   * @brief Whether the fan drives a pin.
   * @param gpio The pin, such as `gpiofanpin` of `cmdline.txt`.
   * @return `true` where `Start()` succeeded and @p gpio is
   *         `kFanConnectorGpio`; `false` otherwise.
   */
  [[nodiscard]] bool Drives(unsigned gpio) const;

  /**
   * @brief Looks at the SoC's temperature at most every `kLookInterval`, and
   *        sets the fan's speed by it.
   *
   * A look reads the fan's settings as the board and the Control Board stored
   * them (`core/cooling/fan_settings.hpp`), asks `FanRegulator::Step()` for
   * the level and writes `FanDuty()` of it to the PWM. Where
   * `FanWorthLogging()` says so it logs a notice, `"Fan "`, the speed in
   * percent, `" % at "`, the temperature to a tenth and `" C, "`, then
   * `"hold "` and the target, or `"on "`, the switch-on, `" off "` and the
   * switch-off temperature, each with `" C"`. Without a temperature, before
   * the first reading or when it failed, a look leaves the fan as it is.
   * Before `Start()` succeeded it does nothing.
   *
   * @param temperature_c The SoC's temperature in degrees Celsius, as the
   *        kernel's `admin::CachedBoard` last took it; none before its first
   *        take or where it failed.
   * @param now The system clock now.
   */
  void Update(std::optional<double> temperature_c, ClockTicks now);

private:
  /// The time between two looks at the temperature: `2` s, four of the
  /// kernel's live readings (`f12::kLiveReadingSeconds`, `0.5` s), so each
  /// look has a reading of its own, and short against the time the SoC with
  /// its heat sink takes to follow the fan.
  static constexpr ClockTicks kLookInterval = std::chrono::duration_cast<ClockTicks>(std::chrono::seconds{2});
  /// The PWM's clock: `50000000` Hz, 50 MHz, PWM1's clock in Raspberry Pi's
  /// Linux (`rp1.dtsi:407` to `:415`).
  static constexpr unsigned kPwmClockHz = 50000000;
  /// The PWM's range, the duty of full speed: `2078` ticks of `kPwmClockHz`,
  /// 41560 ns, the period nearest to Linux's 41566 ns.
  static constexpr unsigned kPwmRange = 2078;
  /// The RP1's PWM block for Circle's `CPWMOutput`: `1`, PWM1; `0` is PWM0.
  static constexpr unsigned kPwmDevice = 1;
  /// The connector's channel of PWM1: `PWM_CHANNEL4`, `4`, which Linux counts
  /// as channel `3` from `0`.
  static constexpr unsigned kPwmChannel = PWM_CHANNEL4;

  /// GPIO `45`, assigned and set to alternate function 0 by `Start()`.
  CGPIOPin m_Pin;
  /// PWM1, in trailing edge mode with the output inverted, as Linux drives
  /// the fan.
  CPWMOutput m_Pwm{kPwmClockHz, kPwmRange, TRUE, TRUE, kPwmDevice};
  /// Whether `Start()` succeeded: `false` until it did.
  bool m_bStarted = false;
  /// The fan's speed from look to look; no integral at the start.
  FanRegulator m_Regulator;
  /// The level written last: none before `Start()` wrote the start level.
  std::optional<int> m_Level;
  /// What the log said last: none before the first line.
  std::optional<FanLogged> m_Logged;
  /// When the last look with a temperature was: none until the first.
  std::optional<ClockTicks> m_LastStep;
  /// When the last look was: none until the first.
  std::optional<ClockTicks> m_LastLook;
};

}  // namespace prvsly

#endif  // RASPPI >= 5

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_KERNEL_PI5_FAN_HPP_
