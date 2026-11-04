/**
 * @file boot_settings.hpp
 * @brief The boot screen's two settings, as the boot screen reads them and
 *        the F12 menu's Display panel shows and writes them.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_BOOT_BOOT_SETTINGS_HPP_
#define PRVSLY_INTERFACE_BOOT_BOOT_SETTINGS_HPP_

#include "core/settings/settings.h"

namespace prvsly::boot {

/** @brief What the boot screen shows, and how long. */
struct BootSettings {
  /// What it shows, as `prvsly_boot_screen()` reads `boot_screen`:
  /// `PRVSLY_BOOT_NONE`, `PRVSLY_BOOT_STILL` or `PRVSLY_BOOT_ANIMATED`;
  /// animated, the setting's default, by default.
  enum prvsly_boot_screen kind = PRVSLY_BOOT_ANIMATED;
  /// How long it stands, in seconds, as `prvsly_boot_screen_time()` reads
  /// `boot_screen_time`: `2` to `6` in steps of `0.5`;
  /// `PRVSLY_SETTING_BOOT_SCREEN_TIME_DEFAULT`, `3.5`, by default.
  double time = PRVSLY_SETTING_BOOT_SCREEN_TIME_DEFAULT;

  /**
   * @brief Whether two hold the same.
   * @param other The other.
   * @return `true` where both settings are the same.
   */
  bool operator==(const BootSettings &other) const = default;
};

/**
 * @brief The boot screen's settings as they stand (`host/settings.h`).
 * @return Both, each its default without the setting and taken into its
 *         range as `core/settings/settings.h` reads it.
 */
[[nodiscard]] BootSettings ReadBootSettings();

}  // namespace prvsly::boot

#endif  // PRVSLY_INTERFACE_BOOT_BOOT_SETTINGS_HPP_
