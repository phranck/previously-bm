/**
 * @file first_start_card.cpp
 * @brief What a card Raspberry Pi Imager wrote asks of the first start: see
 *        `first_start_card.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/first_start_card.hpp"

#include "boards/raspberry-pi/admin/card_password_file.hpp"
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
#include "core/settings/first_start_password.hpp"
#include "core/settings/settings.h"
#include "interface/admin-access/password_file.hpp"
#include "interface/admin-access/stored_hash.hpp"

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
/// The file Raspberry Pi Imager writes the keyboard layout, the hostname and
/// the user's password line into, in the card's root: `"/user-data"`,
/// cloud-init's (`core/input/imager_keyboard.hpp`,
/// `core/network/first_start_hostname.hpp`,
/// `core/settings/first_start_password.hpp`).
constexpr std::string_view kImagerUserDataFile = FirstStartFilePath(FirstStartFile::kUserData);
// A test build replaces a file of the first start with up to `kFirstStartFileBytesMax` bytes, so a check can put back every file the kernel reads whole.
static_assert(input::kImagerUserDataBytesMax <= kFirstStartFileBytesMax && kImagerNetworkBytesMax <= kFirstStartFileBytesMax,
              "a test build takes every file of the first start that the kernel reads whole");
// The first start reads every line of the Imager's that the admin checks.
static_assert(admin::kImagerLineBytesMax <= kFirstStartPasswordBytesMax, "a password line the admin takes fits what the first start reads");
/// What the log says after a password of the Imager's that is not taken:
/// `", the admin shows its claim code"`.
constexpr std::string_view kClaimCodeStays = ", the admin shows its claim code";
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
 * @brief The log's name for the hash of a password line of the Imager's.
 * @param kind The kind `admin::KindOfImagerLine()` gave, not `kNone`.
 * @return `"yescrypt"` or `"sha256crypt"`.
 */
std::string_view HashName(admin::ImagerLineKind kind) { return kind == admin::ImagerLineKind::kYescrypt ? "yescrypt" : "sha256crypt"; }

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

void PrepareFirstStartPassword() {
  CardPasswordFile file;
  std::array<char, admin::kPasswordLineBytesMax> kept{};
  std::array<char, input::kImagerUserDataBytesMax> text{};
  const FirstStartPassword chosen =
      ChooseFirstStartPassword(ReadSmallFile(kImagerUserDataFile, text), file.Read(kept).state != admin::FileState::kAbsent);
  // The value stays out of the log, whatever it is: a password's hash is for the card alone.
  switch (chosen.choice) {
  case FirstStartPasswordChoice::kKeep:
    return;
  case FirstStartPasswordChoice::kNone:
    LogLine(kAdminLogSource, LogNotice) << "First start: the card names no admin password" << kClaimCodeStays;
    return;
  case FirstStartPasswordChoice::kUnreadable:
    LogLine(kAdminLogSource, LogWarning) << "First start: the password in " << kImagerUserDataFile << " cannot be read" << kClaimCodeStays;
    return;
  case FirstStartPasswordChoice::kTake:
    break;
  }
  const admin::ImagerLineKind kind = admin::KindOfImagerLine(chosen.Line());
  if (kind == admin::ImagerLineKind::kNone) {
    LogLine(kAdminLogSource, LogWarning) << "First start: the password in " << kImagerUserDataFile << " is no hash the admin checks"
                                         << kClaimCodeStays;
    return;
  }
  if (!file.Replace(chosen.Line())) {
    LogLine(kAdminLogSource, LogError) << "First start: cannot keep the admin password in " << kCardPasswordPath << kClaimCodeStays;
    return;
  }
  LogLine(kAdminLogSource, LogNotice) << "First start: the admin takes the password set in Raspberry Pi Imager, a " << HashName(kind) << " hash";
}

}  // namespace prvsly
