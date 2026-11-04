/**
 * @file settings_store.hpp
 * @brief The settings of a machine: those of its command line, and those of
 *        its settings file, which win.
 *
 * A board reads the command line and the file and writes the file
 * (`boards/raspberry-pi/settings/card_settings.hpp` on the card,
 * `boards/desktop/settings/` on the host's disk); which text is a setting and
 * which one wins is decided here. Pure computation on text, so
 * `core/settings/settings_store_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_SETTINGS_SETTINGS_STORE_HPP_
#define PRVSLY_CORE_SETTINGS_SETTINGS_STORE_HPP_

#include "core/settings/settings_table.hpp"

#include <cstddef>
#include <span>
#include <string_view>

namespace prvsly {

/**
 * @brief The command line's settings and the settings file's, which win.
 *
 * The Pi's settings (`CardSettings`) and the desktop simulator's
 * (`DesktopSettings` in `boards/desktop/settings/desktop_settings.hpp`) are
 * one; `core/settings/settings.h` names the keys and values.
 */
class SettingsStore {
public:
  /**
   * @brief Reads the command line's settings (`ReadCommandLine()`).
   * @param text The command line, any text.
   * @return How many of its words didn't fit and were left out, from `0`.
   */
  std::size_t LoadCommandLine(std::string_view text);

  /**
   * @brief Reads the settings file's settings (`ReadSettingsFile()`).
   * @param text The file, any text.
   * @return How many of its settings didn't fit and were left out, from
   *         `0`.
   */
  std::size_t LoadFile(std::string_view text);

  /**
   * @brief Writes the file's settings, those read and those set, as the
   *        settings file (`WriteSettingsFile()`).
   * @param out Where the file goes; `kSettingsFileBytesMax` bytes hold any.
   * @return Its length, or `0` if it doesn't fit in @p out.
   */
  std::size_t SaveFile(std::span<char> out) const;

  /**
   * @brief A setting as text.
   * @param key Any key.
   * @param fallback What it is without the setting; may be `nullptr`.
   * @return Its value, valid until the setting changes, or @p fallback.
   */
  [[nodiscard]] const char *Text(std::string_view key, const char *fallback) const;

  /**
   * @brief A setting as a whole number (`ParseSettingInteger()`).
   * @param key Any key.
   * @param fallback What it is without the setting, or with one that isn't a
   *        whole number; any number.
   * @return The number, or @p fallback.
   */
  [[nodiscard]] int Integer(std::string_view key, int fallback) const;

  /**
   * @brief A setting as a number with a fraction (`ParseSettingReal()`).
   * @param key Any key.
   * @param fallback What it is without the setting, or with one that isn't a
   *        finite number; any number.
   * @return The number, or @p fallback.
   */
  [[nodiscard]] double Real(std::string_view key, double fallback) const;

  /**
   * @brief A switch, read by `prvsly_setting_on()`'s rule.
   * @param key Any key.
   * @param fallback What it is without the setting, or with an empty one:
   *        `true` for on, `false` for off.
   * @return `true` for `"1"`, `"yes"`, `"true"` or `"on"`, `false` for any
   *         other value, and @p fallback without one.
   */
  [[nodiscard]] bool On(std::string_view key, bool fallback) const;

  /**
   * @brief Changes a setting among the file's, which win over the command
   *        line; `SaveFile()` writes it.
   *
   * The menu and the emulator's volume set settings through it, and save
   * the file after (`prvsly_setting_set` and `prvsly_settings_save` in
   * `host/settings.h`).
   *
   * @param key The key, as `SettingsTable::Set()` takes it.
   * @param value The value, as `SettingsTable::Set()` takes it.
   * @return `true` once the file's table has it; `false` if it doesn't fit
   *         (`SettingsTable::Set()`).
   */
  bool Set(std::string_view key, std::string_view value);

private:
  SettingsTable m_CommandLine;  ///< The command line's settings; none at the start.
  SettingsTable m_File;         ///< The settings file's, which win; none at the start.
};

}  // namespace prvsly

#endif  // PRVSLY_CORE_SETTINGS_SETTINGS_STORE_HPP_
