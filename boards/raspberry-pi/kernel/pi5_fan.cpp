/**
 * @file pi5_fan.cpp
 * @brief The fan on the fan connector: see `pi5_fan.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/kernel/pi5_fan.hpp"

// The RP1's PWM, which the Pi 4 lacks.
#if RASPPI >= 5

#include "boards/raspberry-pi/kernel/log_source.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "core/cooling/fan_settings.hpp"
#include "host/system.h"

namespace prvsly {

namespace {

/// The decimals of the temperature in the log: `1`, a tenth of a degree.
constexpr unsigned kTemperatureDecimals = 1;

}  // namespace

bool Pi5Fan::Start() {
  if (prvsly_fan_connector() == 0) {
    return false;
  }
  m_Pin.AssignPin(kFanConnectorGpio);
  m_Pin.SetMode(GPIOModeAlternateFunction0);
  if (!m_Pwm.Start()) {
    LogLine(kKernelLogSource, LogWarning) << "Fan: the PWM does not start";
    return false;
  }
  const int level = FanStartLevel(StoredFanSetting().mode);
  m_Pwm.Write(kPwmChannel, FanDuty(level, kPwmRange));
  m_Level = level;
  m_bStarted = true;
  return true;
}

bool Pi5Fan::Drives(unsigned gpio) const { return m_bStarted && gpio == kFanConnectorGpio; }

void Pi5Fan::Update(std::optional<double> temperature_c, ClockTicks now) {
  if (!m_bStarted || (m_LastLook.has_value() && now - *m_LastLook < kLookInterval)) {
    return;
  }
  m_LastLook = now;
  if (!temperature_c) {
    return;
  }
  const FanSetting setting = StoredFanSetting();
  const FanSeconds elapsed{m_LastStep ? Seconds(now - *m_LastStep) : 0.0};
  m_LastStep = now;
  const int level = m_Regulator.Step(setting, *temperature_c, elapsed);
  if (m_Level != level) {
    m_Pwm.Write(kPwmChannel, FanDuty(level, kPwmRange));
    m_Level = level;
  }
  const FanLogged logged{setting, FanPercent(level)};
  if (!FanWorthLogging(m_Logged, logged)) {
    return;
  }
  m_Logged = logged;
  LogLine line(kKernelLogSource, LogNotice);
  line << "Fan " << logged.percent << " % at " << Fixed{*temperature_c, kTemperatureDecimals} << " C, ";
  if (setting.mode == FanMode::Hold) {
    line << "hold " << setting.target_c << " C";
  } else {
    line << "on " << setting.on_c << " C off " << setting.off_c << " C";
  }
}

}  // namespace prvsly

#endif  // RASPPI >= 5
