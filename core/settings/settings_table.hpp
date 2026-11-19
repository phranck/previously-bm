/**
 * @file settings_table.hpp
 * @brief Settings as text, read from the firmware's command line and from
 *        the settings file, and written back to that file.
 *
 * A table holds keys and their values; a later value of a key replaces the
 * earlier one. A machine keeps one table for its command line and one for
 * `PRVSLY_SETTINGS_FILE`, and looks in the file's first, so the file wins
 * (`core/settings/settings_store.hpp`). Pure computation on text, so
 * `core/settings/settings_table_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_SETTINGS_SETTINGS_TABLE_HPP_
#define PRVSLY_CORE_SETTINGS_SETTINGS_TABLE_HPP_

#include <array>
#include <cstddef>
#include <span>
#include <string_view>

namespace prvsly {

/** @brief Keys and their values, at most `kCapacity` of them. */
class SettingsTable {
public:
  /// The longest key: `39` characters. `Set()` refuses a longer one, so the
  /// readers leave out a word or a line with one and count it, and the Pi
  /// logs the count (`CardSettings::Load` in
  /// `boards/raspberry-pi/settings/card_settings.cpp`).
  static constexpr std::size_t kKeyLengthMax = 39;
  /// The longest value: `127` characters, refused and counted as a longer
  /// key is.
  static constexpr std::size_t kValueLengthMax = 127;
  /// The most keys a table holds: `64`. Once it is full, `Set()` refuses a
  /// new key and still takes a new value for a key it holds.
  static constexpr std::size_t kCapacity = 64;

  /**
   * @brief Gives a key a value, replacing the one it had.
   * @param key The key: not empty, at most `kKeyLengthMax` characters, no
   *        NUL.
   * @param value The value: empty or up to `kValueLengthMax` characters, no
   *        NUL.
   * @return `true` once the key has the value; `false`, with the table
   *         unchanged, if either doesn't fit, or the key is new and the table
   *         is full.
   */
  bool Set(std::string_view key, std::string_view value);

  /**
   * @brief A key's value.
   * @param key Any key.
   * @return Its value, terminated by a NUL and valid until the key is set
   *         again; `nullptr` if the table hasn't the key.
   */
  [[nodiscard]] const char *Find(std::string_view key) const;

  /**
   * @brief How many keys the table holds.
   * @return Their number, from `0` to `kCapacity`.
   */
  [[nodiscard]] std::size_t Size() const { return m_nSize; }

  /**
   * @brief A key, in the order the keys were first set.
   * @param index Which, from `0` to `Size() - 1`.
   * @return The key.
   */
  [[nodiscard]] std::string_view KeyAt(std::size_t index) const;

  /**
   * @brief A key's value, in the order the keys were first set.
   * @param index Which, from `0` to `Size() - 1`.
   * @return The value, which may be empty.
   */
  [[nodiscard]] std::string_view ValueAt(std::size_t index) const;

private:
  /** @brief One key and its value, each with its NUL. */
  struct Entry {
    /// The key and its NUL; all `0`, an empty key, until set.
    std::array<char, kKeyLengthMax + 1> key{};
    /// Its value and its NUL; all `0`, an empty value, until set.
    std::array<char, kValueLengthMax + 1> value{};
  };

  /**
   * @brief Where a key is.
   * @param key Any key.
   * @return Its index, from `0` to `Size() - 1`, or `Size()` if the table
   *         hasn't it.
   */
  [[nodiscard]] std::size_t IndexOf(std::string_view key) const;

  /// The keys, in the order first set; the first `m_nSize` hold one.
  std::array<Entry, kCapacity> m_Entries{};
  /// How many of `m_Entries` hold one, from `0` to `kCapacity`; `0` at the
  /// start.
  std::size_t m_nSize = 0;
};

/// The written settings file's first lines, which say what it is: two
/// comment lines, `103` bytes, each ending in CR LF. `ReadSettingsFile()`
/// skips them as it skips every comment.
inline constexpr std::string_view kSettingsFileHeader =
    "# Previously's settings, written by its menu (F12).\r\n"
    "# They win over the same options in cmdline.txt.\r\n";

/// What a written settings file's line holds besides its key and value:
/// `3` bytes, `'='` and CR LF.
inline constexpr std::size_t kSettingsLineExtraBytes = 3;

/// The longest settings file `WriteSettingsFile()` writes: `10919` bytes,
/// the header and a full table of the longest keys and values. The Pi's and
/// the desktop simulator's buffer for the file has that size
/// (`CardSettings` in `boards/raspberry-pi/settings/card_settings.hpp`,
/// `DesktopSettings` in `boards/desktop/settings/desktop_settings.hpp`), so
/// any table fits when written, and a file read that is longer is cut to it.
inline constexpr std::size_t kSettingsFileBytesMax =
    kSettingsFileHeader.size() +
    SettingsTable::kCapacity * (SettingsTable::kKeyLengthMax + SettingsTable::kValueLengthMax + kSettingsLineExtraBytes);

/**
 * @brief Reads the firmware's command line into a table.
 *
 * Words are separated by spaces, tabs and line ends; a word is `key=value`,
 * or a key alone, which gets an empty value. A later word replaces an
 * earlier one of the same key, so a user's option wins over the firmware's.
 * The Pi reads `cmdline.txt` as the firmware passes it on
 * (`CardSettings::CardSettings`), the desktop simulator its own command
 * line.
 *
 * @param text The command line, any text.
 * @param table Where its options go, after those it holds.
 * @return How many words didn't fit and were left out, from `0`.
 */
std::size_t ReadCommandLine(std::string_view text, SettingsTable &table);

/**
 * @brief Reads the settings file into a table.
 *
 * One `key=value` a line, with spaces and tabs around the key and the value
 * left out. Empty lines, lines starting with `'#'` and lines without `'='`
 * are skipped.
 *
 * @param text The file, any text, its lines ending in LF or CR LF.
 * @param table Where its settings go, after those it holds.
 * @return How many lines with a setting didn't fit and were left out, from
 *         `0`.
 */
std::size_t ReadSettingsFile(std::string_view text, SettingsTable &table);

/**
 * @brief Writes a table as the settings file: a header that says what the
 *        file is, then one `key=value` a line, each ending in CR LF.
 * @param table The settings.
 * @param out Where the file goes; `kSettingsFileBytesMax` bytes hold any
 *        table.
 * @return The file's length, from `103` for an empty table to
 *         `kSettingsFileBytesMax`, or `0` if it doesn't fit in @p out.
 */
std::size_t WriteSettingsFile(const SettingsTable &table, std::span<char> out);

/**
 * @brief A setting's value, from the settings file if it has the key, else
 *        from the command line: the file wins.
 * @param file The settings file's table.
 * @param command_line The command line's table.
 * @param key Any key.
 * @return The value, or `nullptr` if neither has the key.
 */
[[nodiscard]] const char *FindSetting(const SettingsTable &file, const SettingsTable &command_line,
                                      std::string_view key);

/**
 * @brief Reads a whole number.
 *
 * The settings' whole numbers go through it (`SettingsStore::Integer()`),
 * and so do the desktop simulator's options from its environment
 * (`boards/desktop/simulator/previously_sim.cpp`).
 *
 * @param value The text, all of it the number: an optional `'-'` and
 *        decimal digits, no `'+'` and no spaces; `nullptr` for none.
 * @param fallback What the number is when @p value isn't one or doesn't fit
 *        an `int`; any number.
 * @return The number, from the smallest to the largest `int`, or
 *         @p fallback.
 */
[[nodiscard]] int ParseSettingInteger(const char *value, int fallback);

/**
 * @brief Reads a number with a fraction.
 *
 * The settings' numbers with a fraction go through it
 * (`SettingsStore::Real()`), as do the desktop simulator's refresh rates.
 *
 * @param value The text, all of it the number, as `strtod()` reads it;
 *        `nullptr` or empty for none.
 * @param fallback What the number is when @p value isn't a finite one; any
 *        number.
 * @return The number, or @p fallback.
 */
[[nodiscard]] double ParseSettingReal(const char *value, double fallback);

}  // namespace prvsly

#endif  // PRVSLY_CORE_SETTINGS_SETTINGS_TABLE_HPP_
