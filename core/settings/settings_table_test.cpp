//
// settings_table_test.cpp
//
// Tests the settings as text (core/settings/settings_table.hpp): a later
// value replaces an earlier one, what is too long or too much is refused
// whole, the command line's words and the settings file's lines are read
// as the kernel reads them, the file written reads back the same, the file
// wins over the command line, and numbers are taken only when all of the
// value is one.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/settings/settings_table.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstring>
#include <string>
#include <string_view>

namespace {

using prvsly::SettingsTable;
using prvsly::test::Check;

/// A buffer large enough for every settings file these tests write.
constexpr std::size_t kFileBytes = 4096;
/// A buffer too small for any settings file, the header alone included.
constexpr std::size_t kTinyFileBytes = 8;
/// The first line every written settings file starts with.
constexpr std::string_view kHeaderStart = "# Previously's settings";

/**
 * @brief Whether a table holds a key with a value.
 * @param table The table.
 * @param key The key.
 * @param value The value.
 * @return True if it does.
 */
bool Holds(const SettingsTable &table, std::string_view key, std::string_view value) {
  const char *found = table.Find(key);
  return found != nullptr && std::string_view{found} == value;
}

void TestTable() {
  const char *name = "table";
  SettingsTable table;
  Check(table.Set("volume", "80") && table.Set("network", "wifi") && table.Set("volume", "60"), name, "three sets");
  Check(Holds(table, "volume", "60") && table.Size() == 2, name, "a later value replaces the earlier one");
  Check(table.KeyAt(0) == "volume" && table.KeyAt(1) == "network", name, "keys keep the order they were first set in");
  Check(table.Find("timezone") == nullptr, name, "a key never set has no value");

  const std::string longest_key(SettingsTable::kKeyLengthMax, 'k');
  const std::string longest_value(SettingsTable::kValueLengthMax, 'v');
  Check(table.Set(longest_key, longest_value) && Holds(table, longest_key, longest_value), name,
        "the longest key and value fit");
  Check(!table.Set(longest_key + "k", "1") && !table.Set("key", longest_value + "v"), name,
        "one character more is refused");
  Check(!table.Set("", "1") && !table.Set(std::string_view{"a\0b", 3}, "1") && !table.Set("a", std::string_view{"1\0", 2}),
        name, "an empty key, and a NUL in a key or value, are refused");
  Check(Holds(table, "volume", "60") && table.Size() == 3, name, "a refused set changes nothing");
}

void TestCapacity() {
  const char *name = "capacity";
  SettingsTable table;
  bool all_set = true;
  for (std::size_t index = 0; index < SettingsTable::kCapacity; ++index) {
    all_set = table.Set("key" + std::to_string(index), "1") && all_set;
  }
  Check(all_set && table.Size() == SettingsTable::kCapacity, name, "a full table");
  Check(!table.Set("one-more", "1") && table.Find("one-more") == nullptr, name, "a new key doesn't fit any more");
  Check(table.Set("key0", "2") && Holds(table, "key0", "2"), name, "a key it holds still takes a new value");

  SettingsTable longest;
  const std::string value(SettingsTable::kValueLengthMax, 'v');
  for (std::size_t index = 0; index < SettingsTable::kCapacity; ++index) {
    std::string key = std::to_string(index);
    key.resize(SettingsTable::kKeyLengthMax, 'k');
    longest.Set(key, value);
  }
  std::array<char, prvsly::kSettingsFileBytesMax> file{};
  Check(longest.Size() == SettingsTable::kCapacity && prvsly::WriteSettingsFile(longest, file) == file.size(), name,
        "a full table of the longest keys and values fills kSettingsFileBytesMax exactly");
}

void TestCommandLine() {
  const char *name = "command line";
  SettingsTable table;
  const std::string too_long_key(SettingsTable::kKeyLengthMax + 1, 'k');
  const std::string text = "  root=/next\tlogging hostname=next5 aspect=1=2\nhostname=next4 " + too_long_key + "=1 =x\r\n";
  Check(prvsly::ReadCommandLine(text, table) == 2, name, "two words left out: a key too long, and no key");
  Check(Holds(table, "root", "/next") && Holds(table, "logging", "") && Holds(table, "aspect", "1=2"), name,
        "key=value, a key alone, and '=' in a value");
  Check(Holds(table, "hostname", "next4"), name, "a later word replaces an earlier one");
  Check(table.Size() == 4 && prvsly::ReadCommandLine("", table) == 0 && table.Size() == 4, name,
        "an empty command line adds nothing");
}

void TestFile() {
  const char *name = "file";
  SettingsTable table;
  const std::string too_long_value(SettingsTable::kValueLengthMax + 1, 'v');
  const std::string text = "# a comment=1\r\n\r\n  network = wifi \r\nno setting\r\nnote=12 34\r\nvolume=" +
                           too_long_value + "\r\ntimezone=60";
  Check(prvsly::ReadSettingsFile(text, table) == 1, name, "one line left out: a value too long");
  Check(Holds(table, "network", "wifi") && Holds(table, "note", "12 34") && Holds(table, "timezone", "60"), name,
        "spaces around key and value left out, inside a value kept, the last line without its end");
  Check(table.Size() == 3 && table.Find("# a comment") == nullptr && table.Find("no setting") == nullptr, name,
        "comments, empty lines and lines without '=' skipped");
}

void TestWrite() {
  const char *name = "write";
  SettingsTable table;
  table.Set("network", "wifi");
  table.Set("timezone", "-300");
  std::array<char, kFileBytes> file{};
  const std::size_t length = prvsly::WriteSettingsFile(table, file);
  const std::string_view written{file.data(), length};
  Check(length > 0 && written.starts_with(kHeaderStart), name, "the file starts with its header");
  Check(written.ends_with("network=wifi\r\ntimezone=-300\r\n"), name, "one key=value a line, in CR LF");
  SettingsTable read_back;
  Check(prvsly::ReadSettingsFile(written, read_back) == 0 && read_back.Size() == 2 && Holds(read_back, "network", "wifi") &&
            Holds(read_back, "timezone", "-300"),
        name, "the file reads back the same");
  std::array<char, kTinyFileBytes> tiny{};
  Check(prvsly::WriteSettingsFile(table, tiny) == 0, name, "a buffer too small gives 0");
  std::array<char, kFileBytes> exact{};
  Check(prvsly::WriteSettingsFile(table, std::span<char>{exact}.first(length)) == length &&
            prvsly::WriteSettingsFile(table, std::span<char>{exact}.first(length - 1)) == 0,
        name, "a buffer of the file's length is enough, one byte less isn't");
}

void TestFileWins() {
  const char *name = "file wins";
  SettingsTable file;
  SettingsTable command_line;
  command_line.Set("network", "ethernet");
  command_line.Set("hostname", "next5");
  file.Set("network", "wifi");
  Check(std::strcmp(prvsly::FindSetting(file, command_line, "network"), "wifi") == 0, name,
        "the file's value over the command line's");
  Check(std::strcmp(prvsly::FindSetting(file, command_line, "hostname"), "next5") == 0, name,
        "the command line's where the file hasn't the key");
  Check(prvsly::FindSetting(file, command_line, "volume") == nullptr, name, "nothing where neither has it");
}

void TestNumbers() {
  const char *name = "numbers";
  Check(prvsly::ParseSettingInteger("80", 1) == 80 && prvsly::ParseSettingInteger("-300", 1) == -300, name,
        "whole numbers, negative ones too");
  Check(prvsly::ParseSettingInteger("80%", 1) == 1 && prvsly::ParseSettingInteger("", 1) == 1 &&
            prvsly::ParseSettingInteger(" 80", 1) == 1 && prvsly::ParseSettingInteger(nullptr, 1) == 1,
        name, "the fallback for text that isn't all a number, empty text and none");
  Check(prvsly::ParseSettingInteger("99999999999", 1) == 1, name, "the fallback for a number too large for an int");
  Check(prvsly::ParseSettingReal("0.95", 1.0) == 0.95 && prvsly::ParseSettingReal("-2", 1.0) == -2.0, name,
        "numbers with and without a fraction");
  Check(prvsly::ParseSettingReal("0.95x", 1.0) == 1.0 && prvsly::ParseSettingReal("", 1.0) == 1.0 &&
            prvsly::ParseSettingReal("inf", 1.0) == 1.0 && prvsly::ParseSettingReal("1e999", 1.0) == 1.0 &&
            prvsly::ParseSettingReal(nullptr, 1.0) == 1.0,
        name, "the fallback for trailing text, empty text, an infinite number and none");
}

}  // namespace

int main() {
  TestTable();
  TestCapacity();
  TestCommandLine();
  TestFile();
  TestWrite();
  TestFileWins();
  TestNumbers();
  return prvsly::test::Finish();
}
