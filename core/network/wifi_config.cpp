/**
 * @file wifi_config.cpp
 * @brief The Wi-Fi file's text: see `wifi_config.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/network/wifi_config.hpp"

#include "core/network/wifi_scan.hpp"
#include "core/text/span_writer.hpp"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <span>
#include <string_view>

namespace prvsly {

namespace {

/// The country's key: `"country="`, a line of its own before the network.
constexpr std::string_view kCountryKey = "country=";
/// What opens the network's block: `"network={"`.
constexpr std::string_view kNetworkOpen = "network={";
/// What closes it, first on its line: `'}'`. The first network's name and
/// password are read up to it.
constexpr char kNetworkClose = '}';
/// The name's key: `"ssid="`.
constexpr std::string_view kNameKey = "ssid=";
/// The password's key: `"psk="`.
constexpr std::string_view kPasswordKey = "psk=";
/// The key management's key: `"key_mgmt="`.
constexpr std::string_view kKeyManagementKey = "key_mgmt=";
/// The key management of a network with a password: `"WPA-PSK"`.
constexpr std::string_view kWpaPsk = "WPA-PSK";
/// The key management of an open network: `"NONE"`.
constexpr std::string_view kNoKeyManagement = "NONE";
/// What a quoted value stands between: `'"'`.
constexpr char kQuote = '"';
/// What ends a line: `'\n'`.
constexpr char kLineEnd = '\n';
/// What a key in the network's block is indented by: `'\t'`, as the card's
/// template has it.
constexpr char kIndent = '\t';
/// What is left out before a key: spaces and tabs.
constexpr std::string_view kLeadingBlanks = " \t";
/// What is left out after a value without a closing quote: spaces, tabs and
/// a Windows line's carriage return.
constexpr std::string_view kTrailingBlanks = " \t\r";
/// The fault of a file without a name.
constexpr std::string_view kNoName = "it names no network";
/// The fault of a name longer than `kSsidBytesMax` bytes.
constexpr std::string_view kLongName = "the network's name is too long";
/// The fault of a name containing a byte that changes the file's structure.
constexpr std::string_view kBadNameBytes = "the network's name contains a NUL or line break";
/// The fault of a password neither empty nor of a length WPA takes.
constexpr std::string_view kBadPassword = "the password is too short or too long";
/// The fault of a password containing a byte Circle's WPA rejects.
constexpr std::string_view kBadPasswordBytes = "the password contains a control byte";
/// The fault of a country code other than two ASCII capital letters.
constexpr std::string_view kBadCountry = "the country code is not two ASCII capital letters";
/// The bytes a name cannot hold without ending or changing its line.
constexpr std::string_view kInvalidNameBytes{"\0\n\r", 3};
/// The first byte Circle's WPA accepts in a passphrase: space, `32`.
constexpr unsigned char kWpaFirstPrintable = 32;
/// Delete, the other byte Circle's WPA rejects in a passphrase: `127`.
constexpr unsigned char kWpaDelete = 127;

/**
 * @brief Text without the blanks at its end.
 * @param text Any text.
 * @return Its view without what it ends with of `kTrailingBlanks`; empty for
 *         blanks alone.
 */
std::string_view WithoutTrailingBlanks(std::string_view text) {
  const std::size_t last = text.find_last_not_of(kTrailingBlanks);
  return last == std::string_view::npos ? std::string_view{} : text.substr(0, last + 1);
}

/**
 * @brief A key's value.
 * @param rest What follows the key's `=` on its line.
 * @return The text between its quote and the line's last quote; without a
 *         closing quote, or without quotes, the rest of the line without the
 *         blanks after it.
 */
std::string_view ValueOf(std::string_view rest) {
  if (rest.empty() || rest.front() != kQuote) {
    return WithoutTrailingBlanks(rest);
  }
  const std::string_view quoted = rest.substr(1);
  const std::size_t last = quoted.rfind(kQuote);
  return last == std::string_view::npos ? WithoutTrailingBlanks(quoted) : quoted.substr(0, last);
}

/** @brief One line of the network's block whose value stands in quotes. */
struct QuotedLine {
  std::string_view key{};    ///< The key with its `=`, as `kNameKey`; empty by default.
  std::string_view value{};  ///< The value, without its quotes; empty by default.
};

/**
 * @brief Writes one line of the network's block: its indent, the key and the
 *        value in quotes.
 * @param writer Where.
 * @param line The key and the value.
 */
void AppendQuoted(SpanWriter &writer, const QuotedLine &line) {
  writer.Append({&kIndent, 1});
  writer.Append(line.key);
  writer.Append({&kQuote, 1});
  writer.Append(line.value);
  writer.Append({&kQuote, 1});
  writer.Append({&kLineEnd, 1});
}

}  // namespace

WifiConfig ParseWifiConfig(std::string_view text) {
  WifiConfig config;
  bool first_network_read = false;
  std::string_view rest = text;
  while (!rest.empty()) {
    const std::size_t end = rest.find(kLineEnd);
    const std::string_view raw = rest.substr(0, end);
    rest = end == std::string_view::npos ? std::string_view{} : rest.substr(end + 1);
    const std::string_view line = raw.substr(std::min(raw.find_first_not_of(kLeadingBlanks), raw.size()));
    if (line.starts_with(kCountryKey)) {
      config.country = ValueOf(line.substr(kCountryKey.size()));
    } else if (first_network_read) {
      continue;
    } else if (line.starts_with(kNetworkClose)) {
      first_network_read = true;
    } else if (line.starts_with(kNameKey) && config.name.empty()) {
      config.name = ValueOf(line.substr(kNameKey.size()));
    } else if (line.starts_with(kPasswordKey) && config.password.empty()) {
      config.password = ValueOf(line.substr(kPasswordKey.size()));
    }
  }
  return config;
}

std::string_view WifiConfigFault(const WifiConfig &config) {
  if (config.name.empty()) {
    return kNoName;
  }
  if (config.name.size() > kSsidBytesMax) {
    return kLongName;
  }
  if (config.name.find_first_of(kInvalidNameBytes) != std::string_view::npos) {
    return kBadNameBytes;
  }
  if (!config.password.empty() && !IsWifiKey(config.password) &&
      (config.password.size() < kWifiPasswordBytesMin || config.password.size() > kWifiPasswordBytesMax)) {
    return kBadPassword;
  }
  if (std::ranges::any_of(config.password, [](char byte) {
        const auto value = static_cast<unsigned char>(byte);
        return value < kWpaFirstPrintable || value == kWpaDelete;
      })) {
    return kBadPasswordBytes;
  }
  if (config.country.size() != kWifiCountryBytes ||
      std::ranges::any_of(config.country, [](char letter) { return letter < 'A' || letter > 'Z'; })) {
    return kBadCountry;
  }
  return {};
}

bool IsWifiKey(std::string_view password) {
  return password.size() == kWifiPskHexDigits &&
         std::ranges::all_of(password, [](char digit) { return std::isxdigit(static_cast<unsigned char>(digit)) != 0; });
}

std::size_t FormatWifiConfig(const WifiConfig &config, std::span<char> out) {
  SpanWriter writer(out);
  writer.Append(kCountryKey);
  writer.Append(config.country);
  writer.Append({&kLineEnd, 1});
  writer.Append({&kLineEnd, 1});
  writer.Append(kNetworkOpen);
  writer.Append({&kLineEnd, 1});
  AppendQuoted(writer, {.key = kNameKey, .value = config.name});
  if (IsWifiKey(config.password)) {
    writer.Append({&kIndent, 1});
    writer.Append(kPasswordKey);
    writer.Append(config.password);
    writer.Append({&kLineEnd, 1});
  } else if (!config.password.empty()) {
    AppendQuoted(writer, {.key = kPasswordKey, .value = config.password});
  }
  writer.Append({&kIndent, 1});
  writer.Append(kKeyManagementKey);
  writer.Append(config.password.empty() ? kNoKeyManagement : kWpaPsk);
  writer.Append({&kLineEnd, 1});
  writer.Append({&kNetworkClose, 1});
  writer.Append({&kLineEnd, 1});
  return writer.Failed() ? 0 : writer.Written().size();
}

}  // namespace prvsly
