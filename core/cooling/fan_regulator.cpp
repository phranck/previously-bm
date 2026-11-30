/**
 * @file fan_regulator.cpp
 * @brief How fast the fan runs: see `fan_regulator.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/cooling/fan_regulator.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace prvsly {

namespace {

/// The highest the integral of `FanMode::Hold` goes, in levels: `180`, which
/// with `kFanLevelMin` alone is full speed.
constexpr double kIntegralMax = kFanLevelMax - kFanLevelMin;
/// A whole, for shares: `100` percent.
constexpr int kWholePercent = 100;

/**
 * @brief A level held to the levels there are.
 * @param level Any level.
 * @return @p level from `kFanLevelOff` to `kFanLevelMax`.
 */
int Bounded(int level) { return std::clamp(level, kFanLevelOff, kFanLevelMax); }

}  // namespace

int FanStartLevel(FanMode mode) { return mode == FanMode::Hold ? kFanLevelMin : kFanLevelOff; }

int FanRegulator::Step(const FanSetting &setting, double temperature_c, double elapsed_seconds) {
  if (m_Mode != setting.mode) {
    m_Integral = 0.0;
    m_Level = FanStartLevel(setting.mode);
    m_Mode = setting.mode;
  }
  m_Level = setting.mode == FanMode::Hold ? HoldStep(setting.target_c, temperature_c, std::max(elapsed_seconds, 0.0))
                                          : OnOffStep(setting, temperature_c);
  return m_Level;
}

int FanRegulator::HoldStep(int target_c, double temperature_c, double elapsed_seconds) {
  const double error = temperature_c - target_c;
  const double unbounded = kFanLevelMin + (kFanLevelsPerKelvin * error) + m_Integral;
  // The integral grows only where it can still move the level: never while
  // the level is at the limit the error pushes it towards.
  const bool pushed_past_max = unbounded >= kFanLevelMax && error > 0.0;
  const bool pushed_past_min = unbounded <= kFanLevelMin && error < 0.0;
  if (!pushed_past_max && !pushed_past_min) {
    m_Integral = std::clamp(m_Integral + (kFanLevelsPerKelvinSecond * error * elapsed_seconds), 0.0, kIntegralMax);
  }
  const double level = kFanLevelMin + (kFanLevelsPerKelvin * error) + m_Integral;
  return static_cast<int>(std::lround(std::clamp(level, double{kFanLevelMin}, double{kFanLevelMax})));
}

int FanRegulator::OnOffStep(const FanSetting &setting, double temperature_c) const {
  if (temperature_c >= setting.on_c) {
    return kFanLevelMax;
  }
  if (temperature_c <= setting.off_c) {
    return kFanLevelOff;
  }
  return m_Level == kFanLevelMax ? kFanLevelMax : kFanLevelOff;
}

unsigned FanDuty(int level, unsigned range) {
  // Rounded to the nearest: half the divisor added before the division.
  const std::uint64_t scaled =
      (std::uint64_t{range} * static_cast<std::uint64_t>(Bounded(level))) + (kFanLevelMax / 2);
  return static_cast<unsigned>(scaled / kFanLevelMax);
}

int FanPercent(int level) { return Bounded(level) * kWholePercent / kFanLevelMax; }

bool FanWorthLogging(const std::optional<FanLogged> &last, const FanLogged &now) {
  if (!last || !(last->setting == now.setting)) {
    return true;
  }
  return std::abs(now.percent - last->percent) >= kFanLoggedPercentStep;
}

}  // namespace prvsly
