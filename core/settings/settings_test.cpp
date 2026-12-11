//
// settings_test.cpp
//
// Tests how the settings the kernel and the menu share are read
// (core/settings/settings.h): the one rule for switches, audio_out's
// names for the headphone jack and for a USB sound device,
// resolution's sizes, scale's range, at its edges, the boot screen's switch
// with the values earlier versions wrote and its seconds' range, which
// hostnames are taken, and
// where the Wi-Fi network's file is. Run from the tree's root, where the card's
// files are.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/settings/settings.h"
#include "core/testing/check.hpp"

#include <cstring>
#include <filesystem>
#include <string>
#include <string_view>

namespace {

using prvsly::test::Check;

void TestAudioOut() {
  const char *name = "audio_out";
  Check(prvsly_audio_out("hdmi") == PRVSLY_SOUND_HDMI, name, "hdmi is HDMI");
  Check(prvsly_audio_out("analog") == PRVSLY_SOUND_HEADPHONES && prvsly_audio_out("headphones") == PRVSLY_SOUND_HEADPHONES,
        name, "analog and headphones are both the headphone jack");
  Check(prvsly_audio_out("usb") == PRVSLY_SOUND_USB && prvsly_audio_out("USB") == PRVSLY_SOUND_AUTO, name,
        "usb is a USB sound device, in lower case");
  Check(prvsly_audio_out("auto") == PRVSLY_SOUND_AUTO && prvsly_audio_out("HDMI") == PRVSLY_SOUND_AUTO &&
            prvsly_audio_out("") == PRVSLY_SOUND_AUTO,
        name, "auto, and anything unknown, is the board's choice");
}

void TestResolution() {
  const char *name = "resolution";
  Check(prvsly_resolution_lines("1920x1080") == 1080 && prvsly_resolution_lines("1280x720") == 720 &&
            prvsly_resolution_lines("1024x768") == 768,
        name, "1080, 720 and 768 lines");
  Check(prvsly_resolution_lines("auto") == 0 && prvsly_resolution_lines("3840x2160") == 0, name,
        "auto, and anything unknown, is the display's preferred mode");
}

void TestScale() {
  const char *name = "scale";
  Check(prvsly_scale(0.9) == 0.9 && prvsly_scale(1.0) == 1.0 && prvsly_scale(0.11) == 0.11, name,
        "0.9, 1 and just above 0.1 stay");
  Check(prvsly_scale(0.1) == 1.0 && prvsly_scale(0.0) == 1.0 && prvsly_scale(-2.0) == 1.0, name,
        "0.1 and below fill the height");
  Check(prvsly_scale(1.01) == 1.0, name, "above 1 fills the height");
}

void TestBootScreen() {
  const char *name = "boot_screen";
  Check(prvsly_boot_screen_on(PRVSLY_SWITCH_ON) && !prvsly_boot_screen_on(PRVSLY_SWITCH_OFF), name,
        "the switch the Control Board writes, on and off");
  Check(prvsly_boot_screen_on(nullptr) && prvsly_boot_screen_on(""), name, "without the setting it shows");
  Check(prvsly_boot_screen_on("still") && prvsly_boot_screen_on("animated") && !prvsly_boot_screen_on("off"), name,
        "the earlier values: still and animated show it, off doesn't");
  Check(prvsly_boot_screen_on("yes") && !prvsly_boot_screen_on("OFF") && !prvsly_boot_screen_on("Animated"), name,
        "any other value as every switch reads it");
}

void TestBootScreenSeconds() {
  const char *name = "boot_screen_seconds";
  Check(prvsly_boot_screen_seconds(PRVSLY_BOOT_SCREEN_SECONDS_MIN) == PRVSLY_BOOT_SCREEN_SECONDS_MIN &&
            prvsly_boot_screen_seconds(PRVSLY_BOOT_SCREEN_SECONDS_MAX) == PRVSLY_BOOT_SCREEN_SECONDS_MAX &&
            prvsly_boot_screen_seconds(PRVSLY_BOOT_SCREEN_SECONDS_MIN + 1) == PRVSLY_BOOT_SCREEN_SECONDS_MIN + 1,
        name, "the ends of the range and a second between stay");
  Check(prvsly_boot_screen_seconds(PRVSLY_BOOT_SCREEN_SECONDS_MIN - 1) == PRVSLY_SETTING_BOOT_SCREEN_SECONDS_DEFAULT &&
            prvsly_boot_screen_seconds(PRVSLY_BOOT_SCREEN_SECONDS_MAX + 1) == PRVSLY_SETTING_BOOT_SCREEN_SECONDS_DEFAULT,
        name, "a second outside the range gives the default");
}

void TestHostname() {
  const char *name = "hostname";
  Check(prvsly_hostname_valid("next4") && prvsly_hostname_valid("my-pi") && prvsly_hostname_valid("4pi") &&
            prvsly_hostname_valid("Pi") && prvsly_hostname_valid(PRVSLY_SETTING_HOSTNAME_DEFAULT),
        name, "letters, digits and a hyphen inside; a digit or a capital first; the default");
  Check(prvsly_hostname_valid("abcdefghijklmnopqrstuvwxyz0123") && !prvsly_hostname_valid("abcdefghijklmnopqrstuvwxyz01234"),
        name, "30 characters, not 31");
  Check(!prvsly_hostname_valid("") && !prvsly_hostname_valid("p") && !prvsly_hostname_valid(nullptr), name,
        "neither nothing nor a single character");
  Check(!prvsly_hostname_valid("-pi") && !prvsly_hostname_valid("pi-"), name, "no hyphen first or last");
  Check(!prvsly_hostname_valid("pi.local") && !prvsly_hostname_valid("pi_4") && !prvsly_hostname_valid("pi 4") &&
            !prvsly_hostname_valid("p\xc3\xafi"),
        name, "no period, underscore, space or letter outside ASCII");
  const char *chosen = "next5";
  Check(prvsly_hostname(chosen) == chosen, name, "a valid name is taken as it is");
  Check(std::strcmp(prvsly_hostname("pi-"), PRVSLY_SETTING_HOSTNAME_DEFAULT) == 0 &&
            std::strcmp(prvsly_hostname(nullptr), PRVSLY_SETTING_HOSTNAME_DEFAULT) == 0,
        name, "an invalid name, or none, gives the default");
}

void TestWifiConfig() {
  const char *name = "wifi config";
  const std::string_view path{PRVSLY_WIFI_CONFIG_PATH};
  Check(path.size() > 1 && path.front() == '/' && path.find('/', 1) == std::string_view::npos, name,
        "a file in the card's root, whatever the root setting says");
  const std::string shipped = "card/" + std::string{path.substr(1)} + ".example";
  Check(std::filesystem::exists(shipped), name, "the card ships a template of the file the network reads");
}

void TestSwitch() {
  const char *name = "switch";
  Check(prvsly_setting_on("1", false) && prvsly_setting_on("yes", false) && prvsly_setting_on("true", false) &&
            prvsly_setting_on("on", false),
        name, "1, yes, true and on are on");
  Check(!prvsly_setting_on("0", true) && !prvsly_setting_on("off", true) && !prvsly_setting_on("ON", true), name,
        "anything else is off, upper case too");
  Check(prvsly_setting_on(nullptr, true) && !prvsly_setting_on(nullptr, false) && prvsly_setting_on("", true), name,
        "without the setting, or with an empty one, the default");
}

}  // namespace

int main() {
  TestSwitch();
  TestAudioOut();
  TestResolution();
  TestScale();
  TestBootScreen();
  TestBootScreenSeconds();
  TestHostname();
  TestWifiConfig();
  return prvsly::test::Finish();
}
