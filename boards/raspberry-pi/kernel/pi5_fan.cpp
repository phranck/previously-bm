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

/// Circle's SoC temperature when it could not be read: `0` C
/// (`lib/cputhrottle.cpp`, `GetTemperature()`).
constexpr unsigned kFailedTemperature = 0;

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
  m_bStarted = true;
  return true;
}

bool Pi5Fan::Drives(unsigned gpio) const { return m_bStarted && gpio == kFanConnectorGpio; }

void Pi5Fan::Update(const CCPUThrottle &throttle, ClockTicks now) {
  if (!m_bStarted || (m_LastLook.has_value() && now - *m_LastLook < kLookInterval)) {
    return;
  }
  m_LastLook = now;
  const unsigned temperature = throttle.GetTemperature();
  if (temperature == kFailedTemperature) {
    return;
  }
  const FanSetting setting{StoredFanMode(), StoredFanOnTemp()};
  const FanLevel level =
      NextFanLevel(setting, static_cast<int>(temperature), m_Level.value_or(FanStartLevel(setting.mode)));
  if (m_Level == level) {
    return;
  }
  m_Pwm.Write(kPwmChannel, FanDuty(level, kPwmRange));
  m_Level = level;
  LogLine(kKernelLogSource, LogNotice) << "Fan " << FanLevelName(level) << " at " << temperature << " C";
}

}  // namespace prvsly

#endif  // RASPPI >= 5
