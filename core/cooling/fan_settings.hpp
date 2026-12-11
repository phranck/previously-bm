/**
 * @file fan_settings.hpp
 * @brief The fan's settings (`FanSetting`), as values any core reads.
 *
 * The kernel drives the fan on core 0 while the Control Board, on the emulator's
 * core, rewrites the settings, so the kernel never reads the settings
 * themselves once the emulator runs. The board stores them here once its
 * settings are read and before the emulator's core starts
 * (`Kernel::StartCard()` in `boards/raspberry-pi/kernel/pi_kernel.cpp`), and
 * the Control Board stores them again whenever its Cooling panel changes one. The
 * kernel reads them at each look at the SoC's temperature, every `2` s
 * (`Pi5Fan::Update()` in `boards/raspberry-pi/kernel/pi5_fan.cpp`), so a
 * change takes effect at the next look.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_COOLING_FAN_SETTINGS_HPP_
#define PRVSLY_CORE_COOLING_FAN_SETTINGS_HPP_

#include "core/cooling/fan_policy.hpp"

namespace prvsly {

/**
 * @brief Stores the fan's settings; any core may call it.
 *
 * Each field is stored on its own, so a core reading at the same time may
 * see some fields new and some old for one look. Every mix of two settings
 * `ReadFanSetting()` made still runs the fan, and the next look reads all of
 * them new.
 *
 * @param setting The settings as `ReadFanSetting()` read them.
 */
void StoreFanSetting(const FanSetting &setting);

/**
 * @brief The fan's settings; any core may ask.
 * @return What `StoreFanSetting()` stored last, or the default `FanSetting`,
 *         as `ReadFanSetting()` reads no settings, before it was ever called.
 */
[[nodiscard]] FanSetting StoredFanSetting();

}  // namespace prvsly

#endif  // PRVSLY_CORE_COOLING_FAN_SETTINGS_HPP_
