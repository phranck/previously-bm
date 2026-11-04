//
// settings_store_test.cpp
//
// Tests the settings of a machine (core/settings/settings_store.hpp): the
// file's settings win over the command line's, a setting is read as text,
// a whole number, a number with a fraction and a switch, a setting changed
// wins and is written to the file, and the command line's are never
// written there.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/settings/settings_store.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstddef>
#include <string_view>

namespace {

using prvsly::SettingsStore;
using prvsly::test::Check;

/**
 * @brief A store with a command line and a file read.
 * @return The store.
 */
SettingsStore Loaded() {
  SettingsStore store;
  (void)store.LoadCommandLine("hostname=next5 scale=1.5 sound=off admin=1");
  (void)store.LoadFile("# a comment\r\nhostname=cube\r\nmouse=3\r\n");
  return store;
}

void TestWins() {
  const char *name = "settings store";
  const SettingsStore store = Loaded();
  Check(std::string_view{store.Text("hostname", "x")} == "cube", name, "the file wins over the command line");
  Check(std::string_view{store.Text("missing", "fallback")} == "fallback", name, "a key neither has is its fallback");
  Check(store.Integer("mouse", 0) == 3 && store.Integer("hostname", 7) == 7, name,
        "a whole number, and the fallback for text");
  Check(store.Real("scale", 0.0) == 1.5, name, "a number with a fraction from the command line");
  Check(!store.On("sound", true) && store.On("admin", false), name, "switches off and on");
}

void TestSet() {
  const char *name = "settings store";
  SettingsStore store = Loaded();
  Check(store.Set("scale", "2") && store.Real("scale", 0.0) == 2.0, name, "a setting changed wins over the command line");
  std::array<char, prvsly::kSettingsFileBytesMax> out{};
  const std::size_t length = store.SaveFile(out);
  const std::string_view file{out.data(), length};
  Check(file.find("scale=2\r\n") != std::string_view::npos && file.find("hostname=cube\r\n") != std::string_view::npos,
        name, "the file holds what it had and what was set");
  Check(file.find("sound") == std::string_view::npos && file.find("next5") == std::string_view::npos, name,
        "and nothing of the command line");
}

}  // namespace

int main() {
  TestWins();
  TestSet();
  return prvsly::test::Finish();
}
