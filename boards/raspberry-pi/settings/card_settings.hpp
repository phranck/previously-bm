/**
 * @file card_settings.hpp
 * @brief The Pi's settings: the options the firmware hands the kernel from
 *        `cmdline.txt`, and the settings file on the card, which wins.
 *
 * The kernel constructs it before anything reads a setting, which reads the
 * command line, and calls `Load()` once the card is mounted. Until the
 * emulator starts only core 0 reads the settings (the kernel, the network's
 * start and the admin's start); from then on only core 1 reads and changes
 * them (the emulator and its menu). The two never overlap, so nothing here
 * locks. What core 0 needs of them afterwards the kernel takes before core 1
 * starts (`Kernel::StartCard()` in
 * `boards/raspberry-pi/kernel/pi_kernel.cpp`): for the admin, the `utcp`
 * setting as a switch the menu stores again on each change
 * (`core/settings/utcp_open.hpp`) and the card's `root` as a copy
 * (`prvsly_next_settle_card_root()` in
 * `emulator/previous/machine/next_machine.h`); for the fan, the `fan`,
 * `fan_target`, `fan_on_temp` and `fan_off_temp` settings as values the menu
 * stores again on each change (`core/cooling/fan_settings.hpp`).
 * Which text is a setting and which wins is `core/settings`'s
 * (`settings_store.hpp`); here is where the Pi reads and writes them.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_SETTINGS_CARD_SETTINGS_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_SETTINGS_CARD_SETTINGS_HPP_

#include "core/settings/settings_store.hpp"
#include "core/settings/settings_table.hpp"

#include <array>
#include <cstddef>

namespace prvsly {

/**
 * @brief The settings from `cmdline.txt` and the card's settings file.
 *
 * The kernel holds the one (`Kernel::m_Settings` in
 * `boards/raspberry-pi/kernel/pi_kernel.hpp`) and reads `enable_logging`
 * from it; the network's start (`StartNetwork` in
 * `boards/raspberry-pi/network/link.cpp`) and the picture and sound
 * (`HostAv`) read theirs, and the emulator and its menu reach it through
 * `host/settings.h` (`boards/raspberry-pi/kernel/host_entry.cpp`).
 */
class CardSettings : public SettingsStore {
public:
  /**
   * @brief Reads the command line from the firmware; core 0, at start.
   *
   * The firmware gives at most `2048` bytes of it (Circle's
   * `TPropertyTagCommandLine`); without its answer there are no command
   * line settings. Options that don't fit the table are counted, and
   * `Load()` logs them.
   */
  CardSettings();
  CardSettings(const CardSettings &) = delete;
  CardSettings &operator=(const CardSettings &) = delete;
  CardSettings(CardSettings &&) = delete;
  CardSettings &operator=(CardSettings &&) = delete;
  ~CardSettings() = default;

  /**
   * @brief Reads the settings file, and logs what didn't fit; core 0, once
   *        the card is mounted and the log runs.
   *
   * `Save()` writes a new file first and only then puts it in place of the
   * old one; where the Pi lost its power between the two, the old file is
   * gone and the new one, the path with `".new"`, is read. Without either
   * there are only the command line's settings. The log hears, from
   * `"settings"`, of options and settings left out and of a file larger than
   * `kSettingsFileBytesMax`, `10919` bytes, whose rest is left out. Whether
   * the card held a settings file at all is kept (`FileFound()`).
   *
   * @param path The file's path on the card: the kernel passes
   *        `"/previously.cfg"` (`kSettingsFile` in
   *        `boards/raspberry-pi/kernel/pi_kernel.cpp`). It lives as long as
   *        the Pi runs, and `Save()` writes to it.
   */
  void Load(const char *path);

  /**
   * @brief Writes the file's settings to the card: to a new file first,
   *        which then takes the old one's place.
   *
   * The menu and the emulator's volume save this way after a change
   * (`prvsly_settings_save()`). A new file that can't be written whole is
   * removed and the old one stays. FatFs renames only onto a free name, so
   * the old file is removed before the new one takes its name.
   *
   * @return `true` once the new file is in place; `false` if `Load()` named
   *         no file, the path with `".new"` is longer than a `TextLine`'s
   *         `255` characters, the settings don't fit the buffer, or the card
   *         refused a step.
   */
  bool Save();

  /**
   * @brief Whether the card held a settings file when `Load()` looked: the
   *        file, its backup or its new file, even one that cannot be read.
   *
   * Nothing writes the file before `Load()`, since `Save()` writes nothing
   * until `Load()` named the file, so `false` here marks a card whose first
   * start this is.
   *
   * @return `true` if one of them was there; `false` before `Load()` and
   *         where the card has none.
   */
  [[nodiscard]] bool FileFound() const { return m_bFileFound; }

  /**
   * @brief The Pi's one settings.
   * @return Them, once constructed; `nullptr` before, and `host/settings.h`'s
   *         calls then give their default and save nothing.
   */
  static CardSettings *Get() { return s_pThis; }

private:
  /// The file, as read or to be written, `kSettingsFileBytesMax` bytes,
  /// which hold any table written; all `0` at the start.
  std::array<char, kSettingsFileBytesMax> m_Buffer{};
  /// The file's path, once `Load()` named it; `nullptr` before, and `Save()`
  /// then writes nothing.
  const char *m_pPath = nullptr;
  /// Whether `Load()` found the settings file, its backup or its new file on
  /// the card; `false` at the start.
  bool m_bFileFound = false;
  /// `cmdline.txt`'s words that didn't fit the table, from `0` up; `0` at
  /// the start. `Load()` logs a count above `0`.
  std::size_t m_nCommandLineLeftOut = 0;

  /// The one settings: `nullptr` until the constructor sets it.
  static CardSettings *s_pThis;
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_SETTINGS_CARD_SETTINGS_HPP_
