/**
 * @file boot_settings.hpp
 * @brief The boot screen's switch and how long it stands, as the boot screen
 *        reads them and the Control Board's Startup panel shows them.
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

/**
 * @brief How long the boot screen's photo and wordmark stand whole, as
 *        `boot_screen_seconds` stands (`host/settings.h`).
 * @return In whole seconds, as `prvsly_boot_screen_seconds()` reads the
 *         setting: `PRVSLY_BOOT_SCREEN_SECONDS_MIN` to
 *         `PRVSLY_BOOT_SCREEN_SECONDS_MAX`, and
 *         `PRVSLY_SETTING_BOOT_SCREEN_SECONDS_DEFAULT` without it or with a
 *         value outside them.
 */
[[nodiscard]] int BootScreenSeconds();

}  // namespace prvsly::boot

#endif  // PRVSLY_INTERFACE_BOOT_BOOT_SETTINGS_HPP_
