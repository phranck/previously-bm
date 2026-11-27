/**
 * @file desktop_settings.hpp
 * @brief The desktop simulator's settings: a command line as `cmdline.txt`
 *        gives the Pi one, and the settings file in the folder that stands
 *        in for the card, which wins.
 *
 * Which text is a setting and which wins is `core/settings`'s
 * (`settings_store.hpp`); here is where the simulator reads and writes them.
 * The emulator and the menu reach them through `host/settings.h`
 * (`prvsly_setting_text()` and the rest in
 * `boards/desktop/simulator/host_entry.cpp`). Only the emulator's thread
 * uses them.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_DESKTOP_SETTINGS_DESKTOP_SETTINGS_HPP_
#define PRVSLY_BOARDS_DESKTOP_SETTINGS_DESKTOP_SETTINGS_HPP_

#include "core/settings/settings_store.hpp"
#include "core/settings/settings_table.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace prvsly::desktop {

/**
 * @brief What `DesktopSettings::Load()` left out because it didn't fit.
 *
 * The simulator reports a count above `0` to the standard error as
 * `"[sim] settings left out: "` (`Simulator::Simulator` in
 * `boards/desktop/simulator/simulator.cpp`).
 */
struct SettingsLeftOut {
  /// The command line's words that didn't fit the table, from `0` up; `0`
  /// by default.
  std::size_t command_line = 0;
  /// The settings file's settings that didn't fit the table, from `0` up;
  /// `0` by default, and without the file.
  std::size_t file = 0;
};

/**
 * @brief The settings from a command line and the settings file.
 *
 * The simulator holds one (`Simulator::Settings()`) and loads it once, as it
 * starts.
 */
class DesktopSettings : public SettingsStore {
public:
  /**
   * @brief Reads the command line and the settings file, once.
   * @param command_line The command line, any text, as `cmdline.txt` holds
   *        one; the simulator passes `PRVSLY_CMDLINE`, empty without it
   *        (`boards/desktop/simulator/previously_sim.cpp`).
   * @param path The settings file's path, which `Save()` writes to; the
   *        simulator passes `PRVSLY_SETTINGS_FILE`, `previously.cfg` in the
   *        folder it runs in. A file not there holds no settings, and only its
   *        first `kSettingsFileBytesMax` bytes, `10919`, are read.
   * @return What didn't fit and was left out.
   */
  SettingsLeftOut Load(std::string_view command_line, std::string path);

  /**
   * @brief Writes the file's settings: to a new file first, the path with
   *        `kNewSuffix`, which then takes the old one's place in one step.
   *
   * The menu and the emulator's volume save this way after a change
   * (`prvsly_settings_save()`), which answers `1` for `true` and `0` for
   * `false`. A failed save leaves the old file as it was.
   *
   * @return `true` once the new file is in place; `false` if `Load()` named
   *         no file, the settings don't fit the buffer, or the host refused
   *         to write the new file or to rename it.
   */
  bool Save();

private:
  /// The settings file's path, from `Load()`; empty at the start, and
  /// `Save()` then writes nothing.
  std::string m_Path;
  /// The file, as read or to be written, `kSettingsFileBytesMax` bytes,
  /// which hold any table written; all `0` at the start.
  std::array<char, kSettingsFileBytesMax> m_Buffer{};
};

}  // namespace prvsly::desktop

#endif  // PRVSLY_BOARDS_DESKTOP_SETTINGS_DESKTOP_SETTINGS_HPP_
