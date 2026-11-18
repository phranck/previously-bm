/**
 * @file boot_settings.hpp
 * @brief The boot screen's switch, as the boot screen reads it and the F12
 *        menu's Display panel shows it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_BOOT_BOOT_SETTINGS_HPP_
#define PRVSLY_INTERFACE_BOOT_BOOT_SETTINGS_HPP_

namespace prvsly::boot {

/**
 * @brief Whether the boot screen shows, as `boot_screen` stands
 *        (`host/settings.h`).
 * @return As `prvsly_boot_screen_on()` reads the setting: `true` without it,
 *         as its default is.
 */
[[nodiscard]] bool BootScreenOn();

}  // namespace prvsly::boot

#endif  // PRVSLY_INTERFACE_BOOT_BOOT_SETTINGS_HPP_
