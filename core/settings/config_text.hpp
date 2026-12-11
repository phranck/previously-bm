/**
 * @file config_text.hpp
 * @brief A configuration file in sections of keys, such as Previous's
 *        `previous.cfg`, as text: read as Python's `configparser` reads it,
 *        written line by line, and the keys another writer changed told apart.
 *
 * The admin reads `previous.cfg` and writes a machine into it
 * (`interface/admin-machine/previous_config.hpp`); the emulator saves it and
 * keeps what the admin wrote meanwhile (`KeptChanges()`, used by
 * `emulator/previous/machine/machine_settings.cpp`). Both read and write the
 * text through this.
 *
 * Pure, so `config_text_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_SETTINGS_CONFIG_TEXT_HPP_
#define PRVSLY_CORE_SETTINGS_CONFIG_TEXT_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace prvsly {

/// What the Python admin's `strip()` and `int()` leave out around a text, as
/// far as ASCII goes: space, tab, line feed, carriage return, form feed and
/// vertical tab.
inline constexpr std::string_view kPythonBlanks = " \t\n\r\f\v";

/// The section Python's `configparser` takes every other section's missing
/// keys from: `"DEFAULT"`. Previous writes none; a file somebody edited may
/// hold one, and it is read as `configparser` reads it.
inline constexpr std::string_view kDefaultSection = "DEFAULT";

/// `previous.cfg`'s section of the machine type, the processor and the
/// chips: `"System"`.
inline constexpr std::string_view kSystemSection = "System";
/// `previous.cfg`'s section of the NeXTdimension boards: `"Dimension"`.
inline constexpr std::string_view kDimensionSection = "Dimension";
/// `previous.cfg`'s section of the memory banks: `"Memory"`.
inline constexpr std::string_view kMemorySection = "Memory";
/// `previous.cfg`'s section of the ROMs the machines start from: `"ROM"`.
inline constexpr std::string_view kRomSection = "ROM";
/// The sections of `previous.cfg` that make the machine: its type, turbo and
/// color boards, processor and chips (`kSystemSection`), its NeXTdimension
/// boards (`kDimensionSection`), its memory and banks (`kMemorySection`) and
/// its ROMs (`kRomSection`). Their keys are one unit for `KeptChanges()`:
/// kept together or not at all, so a file never holds half of one machine
/// and half of another.
inline constexpr std::array<std::string_view, 4> kMachineSections{kSystemSection, kDimensionSection, kMemorySection, kRomSection};

/** @brief The keys of one section that name a ROM file, by the beginning their names share. */
struct RomKeys {
  std::string_view section{};  ///< The section; empty by default.
  std::string_view prefix{};   ///< What every such key's name begins with; empty by default.
};

/// The keys of `previous.cfg` that name a ROM file, as the Python admin's
/// `config.ROM_KEYS` names them: in `kRomSection` those beginning with
/// `"szRom"` (`szRom030FileName`, `szRom040FileName` and
/// `szRomTurboFileName`, which Previous's `rom.c` loads by machine type), and
/// in `kDimensionSection` those beginning with `"szRomFileName"`, each
/// NeXTdimension's. A file that names none starts every machine on the ROM of
/// its kind, which the emulator finds in the card's `roms` folder at its start
/// (`prvsly_next_find_roms()`).
inline constexpr std::array<RomKeys, 2> kRomKeys{{{.section = kRomSection, .prefix = "szRom"}, {.section = kDimensionSection, .prefix = "szRomFileName"}}};

/**
 * @brief One key of the file with its value.
 *
 * The section and the key are views: of constants where code made the
 * setting, of the file's text where `ParseConfig()` read it, which then
 * outlives the setting.
 */
struct Setting {
  std::string_view section{};  ///< The section it belongs to, case and all; empty by default.
  std::string_view key{};      ///< The key, case and all; empty by default.
  std::string value{};         ///< The value, without blanks around it; empty by default.
};

/**
 * @brief Keys and values by section, in the order they stand.
 *
 * The settings of a machine, or everything a file holds. A section with no
 * key is still a section, which `ValueOf()` tells apart from a missing one.
 */
struct Settings {
  std::vector<std::string_view> sections{};  ///< Each section once, in the order it first appears; none by default.
  std::vector<Setting> entries{};            ///< Each key with its value, grouped by section in that order; none by default.
};

/**
 * @brief Adds a key to a set of settings, after the last.
 *
 * The section is added to `Settings::sections` where it is not there yet.
 *
 * @param settings Where the key goes; changed.
 * @param section Its section; outlives @p settings.
 * @param key The key; outlives @p settings.
 * @param value Its value.
 */
void AddSetting(Settings &settings, std::string_view section, std::string_view key, std::string value);

/**
 * @brief Whether a set of settings holds a section, with keys or without.
 * @param settings The settings.
 * @param section The section's name, case and all.
 * @return `true` if it does.
 */
[[nodiscard]] bool HoldsSection(const Settings &settings, std::string_view section);

/**
 * @brief A key's value, as `configparser` reads one.
 * @param settings The settings.
 * @param section The section, case and all.
 * @param key The key, case and all.
 * @return The value; where the section holds no such key, the value of the
 *         key in `kDefaultSection`; `std::nullopt` where the section is not
 *         there at all or neither holds the key. A view into @p settings.
 */
[[nodiscard]] std::optional<std::string_view> ValueOf(const Settings &settings, std::string_view section, std::string_view key);

/** @brief Why a text is no configuration `configparser` would read. */
enum class ConfigProblem : std::uint8_t {
  kNone,              ///< It reads.
  kNoSectionHeader,   ///< A line other than a blank or a comment stands before the first section's header.
  kDuplicateSection,  ///< A section's header stands twice.
  kDuplicateKey,      ///< A key stands twice in one section.
  kNoKey,             ///< A line in a section is neither a header, a comment, a continued value nor a key with `=` or `:`, or its key is empty.
};

/**
 * @brief What a problem is called in the answer that reports it.
 * @param problem Any problem.
 * @return A short sentence in English, such as `"a key stands twice in one
 *         section"`; empty for `ConfigProblem::kNone`.
 */
[[nodiscard]] std::string_view ConfigProblemText(ConfigProblem problem);

/** @brief A text read as a configuration, or why it could not be. */
struct ConfigRead {
  std::optional<Settings> settings{};       ///< Every section and key, where the text reads; `std::nullopt` where it does not.
  ConfigProblem problem = ConfigProblem::kNone;  ///< Why it does not read; `kNone` where it does.
  std::size_t line = 0;                     ///< The line the problem stands on, counted from `1`; `0` where it reads.
};

/**
 * @brief Reads a configuration as Python's `configparser` reads it with the
 *        Python admin's settings.
 *
 * Lines end at `\n`, `\r\n` or `\r`. A section begins with a line `[name]`,
 * the name everything between the first `[` and the last `]`. A key and its
 * value are split at the first `=` or `:`, both kept in their case and
 * without the blanks around them. A line indented deeper than its key's
 * continues the value on a line of its own; a blank line inside a value is
 * kept, blanks at its end are not, and a comment is not. A line whose first character past its blanks is
 * `#` or `;` is a comment, inside a continued value too; a `#` or `;` later
 * in a line belongs to the value. The keys of a
 * section `DEFAULT` stand in for those every other section lacks, as
 * `ValueOf()` reads them. Values are taken as they stand: `%` is no
 * reference to another key.
 *
 * @param text The file's text, any bytes; it outlives the settings, whose
 *        sections and keys are views into it.
 * @return The settings, or the problem and its line where the text is no
 *         configuration.
 */
[[nodiscard]] ConfigRead ParseConfig(std::string_view text);

/** @brief A configuration's new text, and how many of its lines changed. */
struct AppliedConfig {
  std::string text{};       ///< The whole new text, each line ending in `\n` but perhaps the last; empty by default.
  std::size_t changed = 0;  ///< How many lines were replaced or added; `0` where the file held everything already.
};

/**
 * @brief Writes settings into a configuration, leaving everything else
 *        exactly as it stood.
 *
 * Line by line rather than through a parser, which would rewrite the whole
 * file from its own idea of the format. The section is followed while
 * walking, because one key name stands in more than one section. A key the
 * file has is replaced in place as `key = value`; a key a section lacks goes
 * after that section's last line that is not blank, since Previous reads a
 * section up to the next header; a section the file lacks goes at the end
 * with its header after a blank line. A last line without its line end gets
 * one before anything follows it. Lines end in `\n` afterwards, as Python
 * writes the file, whatever they ended in before.
 *
 * @param text The configuration's text, any bytes.
 * @param settings The keys to write, grouped by section in the order they
 *        are added where missing.
 * @return The new text, and how many lines changed.
 */
[[nodiscard]] AppliedConfig ApplySettings(std::string_view text, const Settings &settings);

/**
 * @brief Takes keys out of a configuration, leaving everything else as it
 *        stood, as the Python admin's `config.forget_roms()` takes its keys out.
 *
 * Line by line, the section followed as `ApplySettings()` follows it. A
 * section left with no key at all goes as well, header and all, and where it
 * is the last, so do the blank lines that parted it from the one before. A
 * section that was empty before stays. Lines end in `\n` afterwards, as
 * `ApplySettings()` leaves them.
 *
 * @param text The configuration's text, any bytes.
 * @param settings The keys to take out, by section; their values are not read.
 * @return The new text, and how many lines went.
 */
[[nodiscard]] AppliedConfig RemoveSettings(std::string_view text, const Settings &settings);

/**
 * @brief Takes every key that names a ROM (`kRomKeys`) out of a configuration,
 *        as `RemoveSettings()` takes keys out.
 *
 * What a change of the machine does to its ROM, so the machine starts on the
 * ROM of its kind rather than on one another machine was given: the admin's
 * `ApplySettled()` and the emulator's save of a machine another writer chose
 * (`KeptChanges()`) both go through it.
 *
 * @param text The configuration's text, any bytes.
 * @return The new text, and how many lines went; the text as it was, ends and
 *         all, where it names no ROM.
 */
[[nodiscard]] AppliedConfig ForgetRoms(std::string_view text);

/**
 * @brief Four readings of one configuration file, for `KeptChanges()`.
 *
 * The owner, such as Previous, holds its settings in memory and writes them
 * into the file in a form of its own, which can differ from the text it read
 * them from, as `FALSE` for a flag the file wrote as `1`. So what it last had
 * is read twice: as the text it had them from, and as it writes them.
 */
struct ConfigReadings {
  Settings read{};     ///< The file's text the owner's settings stand in: as it read it, or as it last wrote it; none by default.
  Settings written{};  ///< The same settings as the owner writes them; none by default.
  Settings current{};  ///< The file just before the owner writes it again; none by default.
  Settings own{};      ///< The file as the owner writes it now; none by default.
};

/** @brief What `KeptChanges()` writes over the owner's text. */
struct ConfigChanges {
  Settings kept{};     ///< The keys another writer wrote, with its values; none by default.
  Settings dropped{};  ///< The keys of a unit another writer took out, which stay out; none by default.
};

/**
 * @brief The keys another writer changed in a configuration since its owner
 *        last read or wrote it, and which the owner left as they were.
 *
 * A key is kept where `current` holds it with another value than `read`, or
 * `read` lacks it: somebody else wrote it. And `own` holds it with the value
 * `written` has: the owner did not change it. A key the owner changed itself
 * stays the owner's, since its change is the later one. The keys of
 * `kDefaultSection` are nobody's and never kept, and neither is a key the
 * owner does not write.
 *
 * The keys of @p unit's sections go together instead. Where another writer
 * changed any one of them, or took one out that `read` holds, every one
 * `current` holds and the owner writes otherwise is kept, whether the owner
 * changed it too or not, and every one the other writer took out stays out;
 * where nobody else changed one, the owner's are written whole. So the file
 * holds the other writer's unit or the owner's, and never half of each, and a
 * ROM the admin took out with a machine (`ForgetRoms()`) stays out.
 *
 * @param readings The four readings of the file.
 * @param unit Sections whose keys are kept together, such as
 *        `kMachineSections`; none for every key on its own.
 * @return What to write over `own`, `ApplySettings()` for the kept keys and
 *         then `RemoveSettings()` for the dropped ones; their sections and
 *         keys are views into the texts `current` and `read` were read from.
 */
[[nodiscard]] ConfigChanges KeptChanges(const ConfigReadings &readings, std::span<const std::string_view> unit);

/**
 * @brief The texts of one configuration file around an owner's save, as
 *        `ConfigReadings` holds them read.
 */
struct ConfigTexts {
  std::string_view read{};     ///< The file's text the owner's settings stand in, `ConfigReadings::read`'s; empty by default.
  std::string_view written{};  ///< The same settings as the owner writes them, `ConfigReadings::written`'s; empty by default.
  std::string_view current{};  ///< The file just before the owner writes it again, `ConfigReadings::current`'s; empty by default.
  std::string_view own{};      ///< The file as the owner writes it now, `ConfigReadings::own`'s; empty by default.
};

/**
 * @brief What an owner's save leaves in a configuration that another writer
 *        changed meanwhile.
 *
 * `own` with the keys `KeptChanges()` keeps written over it
 * (`ApplySettings()`), and then the keys it drops taken out
 * (`RemoveSettings()`). The emulator writes this over `previous.cfg` after
 * Previous's save, whether the Control Board or anything else asked for it
 * (`KeepOtherWrites()` in `emulator/previous/machine/machine_settings.cpp`),
 * so a machine the admin chose meanwhile stays whole.
 *
 * @param texts The four texts.
 * @param unit Sections whose keys are kept together, as `KeptChanges()`
 *        takes them: `kMachineSections` for `previous.cfg`.
 * @return The text, and in `AppliedConfig::changed` how many keys were kept
 *         or dropped; `own` as it was and `0` where none was;
 *         `std::nullopt` where one of the texts does not read as a
 *         configuration (`ParseConfig()`).
 */
[[nodiscard]] std::optional<AppliedConfig> KeptText(const ConfigTexts &texts, std::span<const std::string_view> unit);

}  // namespace prvsly

#endif  // PRVSLY_CORE_SETTINGS_CONFIG_TEXT_HPP_
