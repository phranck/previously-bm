/**
 * @file config_text.cpp
 * @brief A configuration file's text read, written and compared: see
 *        `config_text.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/settings/config_text.hpp"

#include "core/text/trim.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace prvsly {

namespace {

/// What `configparser` and the Python admin leave out around a line, a key
/// and a value.
constexpr std::string_view kBlanks = kPythonBlanks;
/// Ends a line, and every line the writing leaves.
constexpr char kLineEnd = '\n';
/// Ends a line alone or before `kLineEnd`, as Python's universal newlines read it.
constexpr char kCarriageReturn = '\r';
/// What a comment line begins with, past its blanks.
constexpr std::string_view kCommentStarts = "#;";
/// Where `configparser` splits a key from its value: the first of these.
constexpr std::string_view kDelimiters = "=:";
/// Where the writing splits a key from its value: the first of these.
constexpr char kWrittenDelimiter = '=';
/// Between a key and its value where the writing puts a line.
constexpr std::string_view kWrittenSeparator = " = ";
/// Opens a section's header.
constexpr char kHeaderOpen = '[';
/// Closes a section's header.
constexpr char kHeaderClose = ']';
/// The fewest characters a header holds: its two brackets.
constexpr std::size_t kHeaderBrackets = 2;

/**
 * @brief Takes the next line off a text.
 * @param rest The text not yet read, not empty; the line and its end are taken off it.
 * @return The line without its end, which is `\n`, `\r\n`, `\r` or the text's end.
 */
std::string_view NextLine(std::string_view &rest) {
  const std::size_t end = rest.find_first_of("\r\n");
  const std::string_view line = rest.substr(0, end);
  if (end == std::string_view::npos) {
    rest = {};
    return line;
  }
  const bool crlf = rest.at(end) == kCarriageReturn && end + 1 < rest.size() && rest.at(end + 1) == kLineEnd;
  rest.remove_prefix(end + (crlf ? 2 : 1));
  return line;
}

/**
 * @brief A section's name, where a stripped line is a header as `configparser`
 *        reads one.
 * @param stripped The line without the blanks around it.
 * @return Everything between its first `[` and its last `]`, at least one
 *         character; `std::nullopt` for a line that is no header.
 */
std::optional<std::string_view> HeaderName(std::string_view stripped) {
  const std::size_t close = stripped.rfind(kHeaderClose);
  if (!stripped.starts_with(kHeaderOpen) || close == std::string_view::npos || close < kHeaderBrackets) {
    return std::nullopt;
  }
  return stripped.substr(1, close - 1);
}

/**
 * @brief The value of a key in one section alone.
 * @param settings The settings.
 * @param section The section.
 * @param key The key.
 * @return Its value, or `std::nullopt` where that section holds no such key.
 */
std::optional<std::string_view> OwnValueOf(const Settings &settings, std::string_view section, std::string_view key) {
  const auto found = std::ranges::find_if(settings.entries, [&](const Setting &setting) { return setting.section == section && setting.key == key; });
  return found != settings.entries.end() ? std::optional<std::string_view>{found->value} : std::nullopt;
}

/**
 * @brief Whether settings hold a key in a section already.
 * @param settings The settings.
 * @param section The section.
 * @param key The key.
 * @return `true` if they do.
 */
bool HoldsKey(const Settings &settings, std::string_view section, std::string_view key) { return OwnValueOf(settings, section, key).has_value(); }

/**
 * @brief A refusal of a text.
 * @param problem Why it does not read.
 * @param line The line, from `1`.
 * @return The answer that holds no settings.
 */
ConfigRead Refused(ConfigProblem problem, std::size_t line) { return {.settings = std::nullopt, .problem = problem, .line = line}; }

/**
 * @brief A value's lines joined as `configparser` joins them.
 * @param lines The value's first line and each line that continued it, a
 *        blank one empty.
 * @return The lines with `\n` between them, without the blanks at the end.
 */
std::string Joined(const std::vector<std::string_view> &lines) {
  std::string value;
  for (std::size_t index = 0; index < lines.size(); ++index) {
    if (index > 0) {
      value += kLineEnd;
    }
    value += lines.at(index);
  }
  value.erase(std::min(value.size(), value.find_last_not_of(kBlanks) + 1));
  return value;
}

/** @brief The keys of one section still to be written, in order. */
struct WantedSection {
  std::string_view name{};                  ///< The section; empty by default.
  std::vector<const Setting *> keys{};      ///< Its keys not written yet; none by default.
};

/**
 * @brief The wanted section of a name.
 * @param wanted Every wanted section.
 * @param name The section the walk is in, `std::nullopt` before the first header.
 * @return The section, or `nullptr` where none is wanted by that name.
 */
WantedSection *WantedNamed(std::vector<WantedSection> &wanted, std::optional<std::string_view> name) {
  if (!name) {
    return nullptr;
  }
  const auto found = std::ranges::find(wanted, *name, &WantedSection::name);
  return found != wanted.end() ? &*found : nullptr;
}

/**
 * @brief A line as the writing writes a key.
 * @param key The key.
 * @param value Its value.
 * @return `key = value` and a line end.
 */
std::string KeyLine(std::string_view key, std::string_view value) {
  return std::string(key) + std::string(kWrittenSeparator) + std::string(value) + kLineEnd;
}

/**
 * @brief Makes sure a line ends before anything is put after it.
 * @param out The lines written so far; changed.
 * @param index Which line.
 */
void Ended(std::vector<std::string> &out, std::size_t index) {
  if (index < out.size() && !out.at(index).ends_with(kLineEnd)) {
    out.at(index) += kLineEnd;
  }
}

/**
 * @brief Puts the keys a section lacks after its last line that is not blank.
 * @param out The lines written so far; changed.
 * @param after That line's place in @p out, `std::nullopt` where nothing was written yet.
 * @param section The section's wanted keys, emptied here; `nullptr` where the
 *        section is not one being written.
 * @return How many lines went in.
 */
std::size_t Inserted(std::vector<std::string> &out, std::optional<std::size_t> after, WantedSection *section) {
  if (section == nullptr || section->keys.empty() || !after) {
    return 0;
  }
  Ended(out, *after);
  std::vector<std::string> added;
  for (const Setting *setting : section->keys) {
    added.push_back(KeyLine(setting->key, setting->value));
  }
  out.insert(out.begin() + static_cast<std::ptrdiff_t>(*after + 1), added.begin(), added.end());
  section->keys.clear();
  return added.size();
}

/**
 * @brief A text's lines, each with its end, the ends made `\n`.
 * @param text Any text.
 * @return Its lines; the last without an end where the text has none.
 */
std::vector<std::string> LinesOf(std::string_view text) {
  std::vector<std::string> lines;
  std::string_view rest = text;
  while (!rest.empty()) {
    const std::size_t before = rest.size();
    const std::string_view line = NextLine(rest);
    const bool ended = line.size() < before;
    lines.push_back(std::string(line) + (ended ? std::string(1, kLineEnd) : std::string()));
  }
  return lines;
}

/**
 * @brief A section's name, where a line stripped of its blanks is a header as
 *        the writing reads one: `[` first, `]` last.
 * @param stripped The line without the blanks around it.
 * @return What stands between the brackets; `std::nullopt` for a line that is no header.
 */
std::optional<std::string_view> WrittenHeader(std::string_view stripped) {
  if (!stripped.starts_with(kHeaderOpen) || !stripped.ends_with(kHeaderClose) || stripped.size() < kHeaderBrackets) {
    return std::nullopt;
  }
  return stripped.substr(1, stripped.size() - kHeaderBrackets);
}

/**
 * @brief The key a line sets, as the Python admin's `_key_of()` reads it.
 * @param line A line, its end and blanks included.
 * @return The key, without the blanks around it; empty for a header, a blank
 *         line, a comment and a line without `kWrittenDelimiter`.
 */
std::string_view KeyOf(std::string_view line) {
  const std::string_view stripped = TrimmedText(line, kBlanks);
  const std::size_t delimiter = stripped.find(kWrittenDelimiter);
  if (delimiter == std::string_view::npos || stripped.starts_with(kHeaderOpen) || kCommentStarts.find(stripped.front()) != std::string_view::npos) {
    return {};
  }
  return TrimmedText(stripped.substr(0, delimiter), kBlanks);
}

/**
 * @brief Takes the lines of some keys out of a text, as `RemoveSettings()` describes.
 * @tparam Doomed What tells a key to go: called with its section and its key, `true` for one that goes.
 * @param text The text.
 * @param doomed That.
 * @return The new text, and how many lines went; @p text as it was where none did.
 */
template <typename Doomed>
AppliedConfig RemovedLines(std::string_view text, const Doomed &doomed) {
  // The sections as the Python admin's `_sections()` makes them: what stands
  // before the first header, then each header with its lines up to the next.
  std::vector<std::vector<std::string>> blocks(1);
  std::vector<std::optional<std::string_view>> names(1);
  const std::vector<std::string> lines = LinesOf(text);
  for (const std::string &line : lines) {
    if (const std::optional<std::string_view> name = WrittenHeader(TrimmedText(line, kBlanks))) {
      blocks.emplace_back();
      names.push_back(name);  // a view into `lines`, which outlives the walk
    }
    blocks.back().push_back(line);
  }
  std::vector<std::string> kept;
  std::size_t gone = 0;
  for (std::size_t index = 0; index < blocks.size(); ++index) {
    const std::vector<std::string> &block = blocks.at(index);
    const std::optional<std::string_view> name = names.at(index);
    std::vector<std::string> held;
    for (const std::string &line : block) {
      const std::string_view key = KeyOf(line);
      if (!name.has_value() || key.empty() || !doomed(name.value(), key)) {
        held.push_back(line);
      }
    }
    const bool emptied = held.size() < block.size() && std::ranges::none_of(held, [](const std::string &line) { return !KeyOf(line).empty(); });
    if (!emptied) {
      gone += block.size() - held.size();
      kept.insert(kept.end(), held.begin(), held.end());
      continue;
    }
    gone += block.size();
    // The last section, so the blank lines that parted it from the one before go with it.
    while (index + 1 == blocks.size() && !kept.empty() && TrimmedText(kept.back(), kBlanks).empty()) {
      kept.pop_back();
      ++gone;
    }
  }
  if (gone == 0) {
    return {.text = std::string(text), .changed = 0};
  }
  AppliedConfig removed{.text = {}, .changed = gone};
  for (const std::string &line : kept) {
    removed.text += line;
  }
  return removed;
}

}  // namespace

void AddSetting(Settings &settings, std::string_view section, std::string_view key, std::string value) {
  if (!HoldsSection(settings, section)) {
    settings.sections.push_back(section);
  }
  settings.entries.push_back({.section = section, .key = key, .value = std::move(value)});
}

bool HoldsSection(const Settings &settings, std::string_view section) { return std::ranges::find(settings.sections, section) != settings.sections.end(); }

std::optional<std::string_view> ValueOf(const Settings &settings, std::string_view section, std::string_view key) {
  if (!HoldsSection(settings, section)) {
    return std::nullopt;
  }
  const std::optional<std::string_view> own = OwnValueOf(settings, section, key);
  return own ? own : OwnValueOf(settings, kDefaultSection, key);
}

std::string_view ConfigProblemText(ConfigProblem problem) {
  switch (problem) {
    case ConfigProblem::kNoSectionHeader:
      return "a line stands before the first section's header";
    case ConfigProblem::kDuplicateSection:
      return "a section stands twice";
    case ConfigProblem::kDuplicateKey:
      return "a key stands twice in one section";
    case ConfigProblem::kNoKey:
      return "a line in a section is no key and value";
    case ConfigProblem::kNone:
      break;
  }
  return {};
}

ConfigRead ParseConfig(std::string_view text) {
  Settings settings;
  std::vector<std::vector<std::string_view>> values;
  std::optional<std::string_view> section;
  std::optional<std::size_t> option;
  std::size_t indent_level = 0;
  std::size_t number = 0;
  std::string_view rest = text;
  while (!rest.empty()) {
    const std::string_view line = NextLine(rest);
    ++number;
    const std::string_view stripped = TrimmedText(line, kBlanks);
    const bool comment = !stripped.empty() && kCommentStarts.find(stripped.front()) != std::string_view::npos;
    if (stripped.empty() || comment) {
      // A blank line belongs to the value being read, a comment to nothing.
      if (!comment && section && option) {
        values.at(*option).emplace_back();
      }
      continue;
    }
    const std::size_t indent = line.find_first_not_of(kBlanks);
    if (section && option && indent > indent_level) {
      values.at(*option).push_back(stripped);
      continue;
    }
    indent_level = indent;
    if (const std::optional<std::string_view> name = HeaderName(stripped)) {
      if (*name != kDefaultSection) {
        if (HoldsSection(settings, *name)) {
          return Refused(ConfigProblem::kDuplicateSection, number);
        }
        settings.sections.push_back(*name);
      }
      section = name;
      option = std::nullopt;
      continue;
    }
    if (!section) {
      return Refused(ConfigProblem::kNoSectionHeader, number);
    }
    const std::size_t delimiter = stripped.find_first_of(kDelimiters);
    const std::string_view key = TrimmedText(stripped.substr(0, delimiter), kBlanks);
    if (delimiter == std::string_view::npos || key.empty()) {
      return Refused(ConfigProblem::kNoKey, number);
    }
    if (HoldsKey(settings, *section, key)) {
      return Refused(ConfigProblem::kDuplicateKey, number);
    }
    settings.entries.push_back({.section = *section, .key = key, .value = {}});
    values.push_back({TrimmedText(stripped.substr(delimiter + 1), kBlanks)});
    option = settings.entries.size() - 1;
  }
  for (std::size_t entry = 0; entry < settings.entries.size(); ++entry) {
    settings.entries.at(entry).value = Joined(values.at(entry));
  }
  return {.settings = std::move(settings), .problem = ConfigProblem::kNone, .line = 0};
}

AppliedConfig ApplySettings(std::string_view text, const Settings &settings) {
  std::vector<WantedSection> wanted;
  for (const std::string_view name : settings.sections) {
    WantedSection &section = wanted.emplace_back(WantedSection{.name = name, .keys = {}});
    for (const Setting &setting : settings.entries) {
      if (setting.section == name) {
        section.keys.push_back(&setting);
      }
    }
  }
  std::vector<std::string> out;
  std::optional<std::string_view> section;
  std::optional<std::size_t> section_end;
  std::size_t changed = 0;
  const std::vector<std::string> lines = LinesOf(text);
  for (const std::string &original : lines) {
    // Every view below points into `lines`, which outlives the walk.
    const std::string_view stripped = TrimmedText(original, kBlanks);
    std::string line = original;
    if (const std::optional<std::string_view> header = WrittenHeader(stripped)) {
      changed += Inserted(out, section_end, WantedNamed(wanted, section));
      section = header;
    } else if (WantedSection *keys = WantedNamed(wanted, section); keys != nullptr && original.find(kWrittenDelimiter) != std::string::npos) {
      const std::string_view key = TrimmedText(std::string_view(original).substr(0, original.find(kWrittenDelimiter)), kBlanks);
      const auto found = std::ranges::find_if(keys->keys, [key](const Setting *setting) { return setting->key == key; });
      if (found != keys->keys.end()) {
        line = KeyLine(key, (*found)->value);
        keys->keys.erase(found);
        if (line != original) {
          ++changed;
        }
      }
    }
    out.push_back(std::move(line));
    if (!stripped.empty()) {
      section_end = out.size() - 1;
    }
  }
  changed += Inserted(out, section_end, WantedNamed(wanted, section));
  // A section the file does not have at all goes at the end with its header.
  for (WantedSection &remaining : wanted) {
    if (remaining.keys.empty()) {
      continue;
    }
    if (!out.empty()) {
      Ended(out, out.size() - 1);
    }
    out.push_back(std::string(1, kLineEnd) + kHeaderOpen + std::string(remaining.name) + kHeaderClose + kLineEnd);
    for (const Setting *setting : remaining.keys) {
      out.push_back(KeyLine(setting->key, setting->value));
    }
    changed += remaining.keys.size();
    remaining.keys.clear();
  }
  AppliedConfig applied{.text = {}, .changed = changed};
  for (const std::string &line : out) {
    applied.text += line;
  }
  return applied;
}

AppliedConfig RemoveSettings(std::string_view text, const Settings &settings) {
  return RemovedLines(text, [&settings](std::string_view section, std::string_view key) { return OwnValueOf(settings, section, key).has_value(); });
}

AppliedConfig ForgetRoms(std::string_view text) {
  return RemovedLines(text, [](std::string_view section, std::string_view key) {
    return std::ranges::any_of(kRomKeys, [&](const RomKeys &roms) { return roms.section == section && key.starts_with(roms.prefix); });
  });
}

ConfigChanges KeptChanges(const ConfigReadings &readings, std::span<const std::string_view> unit) {
  const auto in_unit = [unit](const Setting &setting) { return std::ranges::find(unit, setting.section) != unit.end(); };
  const auto written_by_another = [&readings](const Setting &setting) {
    const std::optional<std::string_view> read = OwnValueOf(readings.read, setting.section, setting.key);
    return !read || *read != setting.value;
  };
  // A key of the unit the other writer took out: the owner had it, the file has it no more.
  const auto taken_out = [&readings, &in_unit](const Setting &setting) {
    return in_unit(setting) && !OwnValueOf(readings.current, setting.section, setting.key).has_value();
  };
  // One key of the unit written or taken out by another writer, and the unit is that writer's whole.
  const bool unit_written_by_another =
      std::ranges::any_of(readings.current.entries, [&](const Setting &setting) { return in_unit(setting) && written_by_another(setting); }) ||
      std::ranges::any_of(readings.read.entries, taken_out);
  Settings dropped;
  if (unit_written_by_another) {
    for (const Setting &setting : readings.read.entries) {
      if (taken_out(setting) && OwnValueOf(readings.own, setting.section, setting.key).has_value()) {
        AddSetting(dropped, setting.section, setting.key, {});
      }
    }
  }
  Settings kept;
  for (const Setting &setting : readings.current.entries) {
    if (setting.section == kDefaultSection) {
      continue;
    }
    const std::optional<std::string_view> written = OwnValueOf(readings.written, setting.section, setting.key);
    const std::optional<std::string_view> own = OwnValueOf(readings.own, setting.section, setting.key);
    const bool keep = in_unit(setting) ? unit_written_by_another && own && *own != setting.value
                                       : written_by_another(setting) && written && own && *own == *written;
    if (keep) {
      AddSetting(kept, setting.section, setting.key, setting.value);
    }
  }
  return {.kept = std::move(kept), .dropped = std::move(dropped)};
}

std::optional<AppliedConfig> KeptText(const ConfigTexts &texts, std::span<const std::string_view> unit) {
  ConfigRead read = ParseConfig(texts.read);
  ConfigRead written = ParseConfig(texts.written);
  ConfigRead current = ParseConfig(texts.current);
  ConfigRead own = ParseConfig(texts.own);
  if (!read.settings || !written.settings || !current.settings || !own.settings) {
    return std::nullopt;
  }
  const ConfigChanges changes = KeptChanges({.read = std::move(*read.settings),
                                             .written = std::move(*written.settings),
                                             .current = std::move(*current.settings),
                                             .own = std::move(*own.settings)},
                                            unit);
  const std::size_t keys = changes.kept.entries.size() + changes.dropped.entries.size();
  if (keys == 0) {
    return AppliedConfig{.text = std::string(texts.own), .changed = 0};
  }
  return AppliedConfig{.text = RemoveSettings(ApplySettings(texts.own, changes.kept).text, changes.dropped).text, .changed = keys};
}

}  // namespace prvsly
