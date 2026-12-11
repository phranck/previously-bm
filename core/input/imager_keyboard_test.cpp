//
// imager_keyboard_test.cpp
//
// Tests reading the keyboard layout Raspberry Pi Imager wrote into user-data
// (core/input/imager_keyboard.hpp): the layout as Imager 2 writes it among
// the file's other keys, plain and with YAML's escapes and Windows line
// ends, the layout of the Control Board it is, a name none of them has, and a file
// that names none.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/input/imager_keyboard.hpp"

#include "core/input/keyboard_layout.hpp"
#include "core/testing/check.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace {

using prvsly::input::ImagerKeyboard;
using prvsly::input::kImagerLayoutBytesMax;
using prvsly::input::LayoutNamed;
using prvsly::test::Check;

constexpr const char *kName = "imager keyboard";

/// `user-data` as Imager 2 writes it with a hostname, a time zone, a German
/// keyboard and a user (`generateCloudInitUserData()` of rpi-imager v2.0.12).
constexpr std::string_view kImagerUserData = "#cloud-config\n"
                                             "hostname: \"next5\"\n"
                                             "manage_etc_hosts: true\n"
                                             "packages:\n"
                                             "- avahi-daemon\n"
                                             "apt:\n"
                                             "  preserve_sources_list: true\n"
                                             "timezone: \"Europe/Berlin\"\n"
                                             "keyboard:\n"
                                             "  model: pc105\n"
                                             "  layout: \"de\"\n"
                                             "users:\n"
                                             "- name: \"pi\"\n"
                                             "  groups: users,adm,dialout\n";

/**
 * @brief The layout's name a file gives.
 * @param text The file.
 * @return Its name, or `"none"` where the file gives no layout.
 */
std::string NameIn(std::string_view text) {
  const std::optional<ImagerKeyboard> keyboard = ImagerKeyboard::Read(text);
  return keyboard ? std::string{keyboard->Name()} : std::string{"none"};
}

void TestImagerFile() {
  const std::optional<ImagerKeyboard> keyboard = ImagerKeyboard::Read(kImagerUserData);
  Check(keyboard && keyboard->Name() == "de" && keyboard->Layout() == LayoutNamed("de"), kName,
        "Imager 2's file gives the German layout among its other keys");
  Check(NameIn("keyboard:\r\n  model: pc105\r\n  layout: \"gb\"\r\n") == "gb", kName, "Windows line ends");
  Check(NameIn("keyboard:\n  layout: se\n") == "se", kName, "a plain value");
  Check(NameIn("keyboard:\n  layout: \"\\x63h\"\n") == "ch", kName, "a value with YAML's escapes");
}

void TestUnknown() {
  const std::optional<ImagerKeyboard> keyboard = ImagerKeyboard::Read("keyboard:\n  model: pc105\n  layout: \"latam\"\n");
  Check(keyboard && keyboard->Name() == "latam" && !keyboard->Layout(), kName,
        "a layout the menu does not have keeps its name and is none of the menu's");
}

void TestNone() {
  Check(NameIn("") == "none", kName, "no file");
  Check(NameIn("hostname: \"next5\"\ntimezone: \"Europe/Berlin\"\n") == "none", kName, "a file without a keyboard");
  Check(NameIn("keyboard:\n  model: pc105\nlayout: \"de\"\n") == "none", kName,
        "a layout after the keyboard's lines have ended belongs to no keyboard");
  Check(NameIn("layout: \"de\"\nkeyboard:\n  model: pc105\n") == "none", kName, "a layout before the keyboard");
  Check(NameIn("keyboard:\n  layout: \"\"\n") == "none", kName, "an empty layout");
  Check(NameIn("keyboard:\n  layout: \"" + std::string(kImagerLayoutBytesMax + 1, 'x') + "\"\n") == "none", kName,
        "a name longer than kImagerLayoutBytesMax");
  Check(NameIn("keyboard:\n  layout: \"d\\qe\"\n") == "none", kName, "an escape YAML does not have");
}

}  // namespace

int main() {
  TestImagerFile();
  TestUnknown();
  TestNone();
  return prvsly::test::Finish();
}
