/**
 * @file first_start_card.cpp
 * @brief What a card Raspberry Pi Imager wrote asks of the first start: see
 *        `first_start_card.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/first_start_card.hpp"

#include "boards/raspberry-pi/admin/log_source.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "boards/raspberry-pi/storage/card.hpp"
#include "core/input/imager_keyboard.hpp"
#include "core/input/keyboard_layout.hpp"
#include "core/input/keyboard_layout_table.hpp"
#include "core/memory/span_at.hpp"
#include "core/network/first_start_hostname.hpp"
#include "core/network/first_start_network.hpp"
#include "core/network/wifi_config.hpp"
#include "core/settings/first_start_files.hpp"
#include "core/settings/settings.h"

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly {

namespace {

/// The file Raspberry Pi Imager writes the network into, in the card's root:
/// `"/network-config"`, cloud-init's (`core/network/imager_network.hpp`).
constexpr std::string_view kImagerNetworkFile = FirstStartFilePath(FirstStartFile::kNetworkConfig);
/// The file Raspberry Pi Imager writes the keyboard layout and the hostname
/// into, in the card's root: `"/user-data"`, cloud-init's
/// (`core/input/imager_keyboard.hpp`, `core/network/first_start_hostname.hpp`).
constexpr std::string_view kImagerUserDataFile = FirstStartFilePath(FirstStartFile::kUserData);
// A test build replaces a file of the first start with up to `kFirstStartFileBytesMax` bytes, so a check can put back every file the kernel reads whole.
static_assert(input::kImagerUserDataBytesMax <= kFirstStartFileBytesMax && kImagerNetworkBytesMax <= kFirstStartFileBytesMax,
              "a test build takes every file of the first start that the kernel reads whole");
/// The command line's key the Imager writes the Wi-Fi country with:
/// `"cfg80211.ieee80211_regdom"`, which Linux's Wi-Fi reads.
constexpr const char *kCommandLineCountry = "cfg80211.ieee80211_regdom";

/**
 * @brief Reads a small file whole.
 * @param path Its path on the card.
 * @param out Where its bytes go.
 * @return A view of them in @p out; empty without the file, where it cannot
 *         be read, and for a file larger than @p out.
 */
std::string_view ReadSmallFile(std::string_view path, std::span<char> out) {
  card::File file;
  std::size_t read = 0;
  if (file.Open(path, card::Mode::Read) != card::Result::Ok || file.Read(out, read) != card::Result::Ok || !file.AtEnd()) {
    return {};
  }
  return {out.data(), read};
}

/**
 * @brief Writes the Wi-Fi file in place of none.
 * @param config The network, which `ChooseFirstStartNetwork()` checked.
 * @return `true` once the whole file is on the card.
 */
bool WriteWifiFile(const WifiConfig &config) {
  std::array<char, kWifiConfigBytesMax> text{};
  const std::size_t length = FormatWifiConfig(config, text);
  card::File file;
  if (length == 0 || file.Open(PRVSLY_WIFI_CONFIG_PATH, card::Mode::Write) != card::Result::Ok) {
    return false;
  }
  const bool whole = file.Write(std::span<const char>{text}.first(length)) == card::Result::Ok;
  return file.Close() == card::Result::Ok && whole;
}

}  // namespace

void PrepareFirstStartNetwork(CardSettings &settings) {
  std::array<char, kImagerNetworkBytesMax> imager{};
  const char *country = settings.Text(kCommandLineCountry, nullptr);
  const FirstStartNetwork chosen = ChooseFirstStartNetwork(
      {.network_config = ReadSmallFile(kImagerNetworkFile, imager),
       .has_wifi_file = card::Stat(PRVSLY_WIFI_CONFIG_PATH, nullptr) == card::Result::Ok,
       .network_off = std::string_view{settings.Text(PRVSLY_SETTING_NETWORK, PRVSLY_SETTING_NETWORK_DEFAULT)} == PRVSLY_NETWORK_OFF,
       .command_line_country = country == nullptr ? std::string_view{} : std::string_view{country}});
  std::string_view medium;
  switch (chosen.medium) {
  case FirstStartMedium::kKeep:
    LogLine(kAdminLogSource, LogNotice) << "First start: the network stays as the card has it";
    return;
  case FirstStartMedium::kEthernet:
    medium = PRVSLY_NETWORK_ETHERNET;
    LogLine(kAdminLogSource, LogNotice) << "First start over Ethernet";
    break;
  case FirstStartMedium::kWifi: {
    const std::optional<ImagerWifi> &wifi = chosen.wifi;
    if (!wifi || !WriteWifiFile(wifi->Config())) {
      LogLine(kAdminLogSource, LogError) << "First start: cannot write " << PRVSLY_WIFI_CONFIG_PATH;
      return;
    }
    medium = PRVSLY_NETWORK_WIFI;
    LogLine(kAdminLogSource, LogNotice) << "First start over Wi-Fi, country " << wifi->Config().country;
    break;
  }
  }
  if (!settings.Set(PRVSLY_SETTING_NETWORK, medium) || !settings.Save()) {
    LogLine(kAdminLogSource, LogError) << "First start: cannot keep the network in the settings file";
  }
}

void PrepareFirstStartKeyboard(CardSettings &settings) {
  if (settings.Text(PRVSLY_SETTING_KEYBOARD, nullptr) != nullptr) {
    return;
  }
  std::array<char, input::kImagerUserDataBytesMax> text{};
  const std::optional<input::ImagerKeyboard> imager = input::ImagerKeyboard::Read(ReadSmallFile(kImagerUserDataFile, text));
  if (!imager) {
    LogLine(kAdminLogSource, LogNotice) << "First start: the card names no keyboard layout, the Cockpit types as U.S.";
    return;
  }
  const std::optional<std::size_t> layout = imager->Layout();
  if (!layout) {
    LogLine(kAdminLogSource, LogWarning) << "First start: the keyboard layout " << imager->Name()
                                         << " is none of the Cockpit's, it types as U.S.";
  }
  const input::LayoutName &chosen = At(std::span{input::kLayoutNames}, layout.value_or(input::kUsLayout));
  if (!settings.Set(PRVSLY_SETTING_KEYBOARD, chosen.xkb) || !settings.Save()) {
    LogLine(kAdminLogSource, LogError) << "First start: cannot keep the keyboard layout in the settings file";
    return;
  }
  LogLine(kAdminLogSource, LogNotice) << "First start: the Cockpit types as " << chosen.shown;
}

void PrepareFirstStartHostname(CardSettings &settings) {
  std::array<char, input::kImagerUserDataBytesMax> text{};
  const FirstStartHostname chosen =
      ChooseFirstStartHostname(ReadSmallFile(kImagerUserDataFile, text), settings.Text(PRVSLY_SETTING_HOSTNAME, nullptr) != nullptr);
  switch (chosen.choice) {
  case FirstStartHostnameChoice::kKeep:
    return;
  case FirstStartHostnameChoice::kNone:
    LogLine(kAdminLogSource, LogNotice) << "First start: the card names no hostname, the Pi is called " << PRVSLY_SETTING_HOSTNAME_DEFAULT;
    return;
  case FirstStartHostnameChoice::kInvalid:
    // The value stays out of the log: it is whatever the file holds, and only a
    // name that passed the check is text the log and the network may carry.
    LogLine(kAdminLogSource, LogWarning) << "First start: the hostname in " << kImagerUserDataFile
                                         << " is no hostname, the Pi is called " << PRVSLY_SETTING_HOSTNAME_DEFAULT;
    return;
  case FirstStartHostnameChoice::kTake:
    break;
  }
  if (!settings.Set(PRVSLY_SETTING_HOSTNAME, chosen.Name()) || !settings.Save()) {
    LogLine(kAdminLogSource, LogError) << "First start: cannot keep the hostname in the settings file";
    return;
  }
  LogLine(kAdminLogSource, LogNotice) << "First start: the Pi is called " << chosen.Name();
}

}  // namespace prvsly
