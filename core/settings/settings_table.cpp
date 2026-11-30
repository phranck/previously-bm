/**
 * @file settings_table.cpp
 * @brief Settings as text: see `settings_table.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/settings/settings_table.hpp"

#include "core/memory/span_at.hpp"
#include "core/numbers/whole_number.hpp"
#include "core/text/span_writer.hpp"
#include "core/text/trim.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace prvsly {

namespace {

/// What separates the command line's words: space, tab, CR and LF.
constexpr std::string_view kCommandLineSpace = " \t\r\n";
/// What is left out around a settings file's line, key and value: space,
/// tab and CR, so a line ending in CR LF leaves its CR here.
constexpr std::string_view kLineSpace = " \t\r";
/// What ends a settings file's line: LF.
constexpr char kLineEnd = '\n';
/// What separates a key from its value: `'='`, the first one in a word or
/// line; any later one belongs to the value.
constexpr char kAssign = '=';
/// What starts a comment line in the settings file: `'#'`.
constexpr char kComment = '#';
/// What the written settings file's lines end in: CR LF, so a computer of
/// any kind shows them as lines.
constexpr std::string_view kFileLineEnd = "\r\n";

/**
 * @brief Copies text and a NUL into a buffer.
 * @param text The text, at most `out.size() - 1` characters.
 * @param out The buffer.
 */
void CopyWithNul(std::string_view text, std::span<char> out) {
  std::copy(text.begin(), text.end(), out.begin());
  At(out, text.size()) = '\0';
}

/** @brief A key and its value, as `key=value` holds them. */
struct Assignment {
  std::string_view key;    ///< What is before the first `'='`; all of it without one.
  std::string_view value;  ///< What is after it; empty without one.
};

/**
 * @brief Splits `key=value` into its key and value.
 * @param text Any text; without `'='` all of it is the key.
 * @return The key and the value.
 */
Assignment SplitAssignment(std::string_view text) {
  const std::size_t assign = text.find(kAssign);
  return {.key = text.substr(0, assign),
          .value = assign == std::string_view::npos ? std::string_view{} : text.substr(assign + 1)};
}

/** @brief A number with no name, for CI's red run. @return It. */
[[maybe_unused]] int RedRun() { return 4711; }

}  // namespace

bool SettingsTable::Set(std::string_view key, std::string_view value) {
  if (key.empty() || key.size() > kKeyLengthMax || value.size() > kValueLengthMax ||
      key.find('\0') != std::string_view::npos || value.find('\0') != std::string_view::npos) {
    return false;
  }
  const std::size_t index = IndexOf(key);
  if (index == m_nSize) {
    if (m_nSize == kCapacity) {
      return false;
    }
    CopyWithNul(key, m_Entries.at(index).key);
    ++m_nSize;
  }
  CopyWithNul(value, m_Entries.at(index).value);
  return true;
}

const char *SettingsTable::Find(std::string_view key) const {
  const std::size_t index = IndexOf(key);
  return index == m_nSize ? nullptr : m_Entries.at(index).value.data();
}

std::string_view SettingsTable::KeyAt(std::size_t index) const { return m_Entries.at(index).key.data(); }

std::string_view SettingsTable::ValueAt(std::size_t index) const { return m_Entries.at(index).value.data(); }

std::size_t SettingsTable::IndexOf(std::string_view key) const {
  for (std::size_t index = 0; index < m_nSize; ++index) {
    if (KeyAt(index) == key) {
      return index;
    }
  }
  return m_nSize;
}

std::size_t ReadCommandLine(std::string_view text, SettingsTable &table) {
  std::size_t left_out = 0;
  std::size_t position = 0;
  for (;;) {
    const std::size_t start = text.find_first_not_of(kCommandLineSpace, position);
    if (start == std::string_view::npos) {
      return left_out;
    }
    const std::size_t end = std::min(text.find_first_of(kCommandLineSpace, start), text.size());
    const Assignment assignment = SplitAssignment(text.substr(start, end - start));
    if (!table.Set(assignment.key, assignment.value)) {
      ++left_out;
    }
    position = end;
  }
}

std::size_t ReadSettingsFile(std::string_view text, SettingsTable &table) {
  std::size_t left_out = 0;
  std::size_t position = 0;
  while (position < text.size()) {
    const std::size_t end = std::min(text.find(kLineEnd, position), text.size());
    const std::string_view line = TrimmedText(text.substr(position, end - position), kLineSpace);
    position = end + 1;
    if (line.empty() || line.front() == kComment || line.find(kAssign) == std::string_view::npos) {
      continue;
    }
    const Assignment assignment = SplitAssignment(line);
    if (!table.Set(TrimmedText(assignment.key, kLineSpace), TrimmedText(assignment.value, kLineSpace))) {
      ++left_out;
    }
  }
  return left_out;
}

std::size_t WriteSettingsFile(const SettingsTable &table, std::span<char> out) {
  SpanWriter writer(out);
  writer.Append(kSettingsFileHeader);
  for (std::size_t index = 0; index < table.Size(); ++index) {
    writer.Append(table.KeyAt(index));
    writer.Append(std::string_view{&kAssign, 1});
    writer.Append(table.ValueAt(index));
    writer.Append(kFileLineEnd);
  }
  return writer.Failed() ? 0 : writer.Written().size();
}

const char *FindSetting(const SettingsTable &file, const SettingsTable &command_line, std::string_view key) {
  const char *value = file.Find(key);
  return value != nullptr ? value : command_line.Find(key);
}

int ParseSettingInteger(const char *value, int fallback) {
  if (value == nullptr) {
    return fallback;
  }
  return WholeNumber<int>(value).value_or(fallback);
}

double ParseSettingReal(const char *value, double fallback) {
  if (value == nullptr || *value == '\0') {
    return fallback;
  }
  char *end = nullptr;
  const double number = std::strtod(value, &end);
  return *end == '\0' && std::isfinite(number) ? number : fallback;
}

}  // namespace prvsly
