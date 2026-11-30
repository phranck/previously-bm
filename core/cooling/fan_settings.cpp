/**
 * @file fan_settings.cpp
 * @brief The fan's settings as values any core reads: see
 *        `fan_settings.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/cooling/fan_settings.hpp"

#include <atomic>

namespace {

/// The settings `prvsly::FanSetting` starts with, which the stored ones start
/// with too.
constexpr prvsly::FanSetting kStartSetting{};

/// How the fan runs: `kStartSetting`'s until `prvsly::StoreFanSetting()`. One
/// core stores it while another loads it, so it is atomic, as are the three
/// below.
std::atomic<prvsly::FanMode> s_FanMode{kStartSetting.mode};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the settings every core shares, see above
/// The temperature `FanMode::Hold` holds, in whole degrees Celsius:
/// `kStartSetting`'s until `prvsly::StoreFanSetting()`.
std::atomic<int> s_FanTarget{kStartSetting.target_c};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the settings every core shares, see above
/// The switch-on temperature, in whole degrees Celsius: `kStartSetting`'s
/// until `prvsly::StoreFanSetting()`.
std::atomic<int> s_FanOn{kStartSetting.on_c};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the settings every core shares, see above
/// The switch-off temperature, in whole degrees Celsius: `kStartSetting`'s
/// until `prvsly::StoreFanSetting()`.
std::atomic<int> s_FanOff{kStartSetting.off_c};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the settings every core shares, see above

}  // namespace

namespace prvsly {

void StoreFanSetting(const FanSetting &setting) {
  s_FanTarget.store(setting.target_c, std::memory_order_release);
  s_FanOn.store(setting.on_c, std::memory_order_release);
  s_FanOff.store(setting.off_c, std::memory_order_release);
  s_FanMode.store(setting.mode, std::memory_order_release);
}

FanSetting StoredFanSetting() {
  FanSetting setting;
  setting.mode = s_FanMode.load(std::memory_order_acquire);
  setting.target_c = s_FanTarget.load(std::memory_order_acquire);
  setting.on_c = s_FanOn.load(std::memory_order_acquire);
  setting.off_c = s_FanOff.load(std::memory_order_acquire);
  return setting;
}

}  // namespace prvsly
