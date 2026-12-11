//
// wifi_config_test.cpp
//
// Tests the Wi-Fi file's text (core/network/wifi_config.hpp): the name,
// password and country read from the card's template and from a file with
// blanks, Windows line ends, quotes inside a name and a second network; the
// file written in the form of the card's template, as the Control Board writes
// it, for a secure and for an open network, and read back the same; and what
// keeps a file from being written.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/network/wifi_config.hpp"

#include "core/network/wifi_scan.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstddef>
#include <fstream>
#include <iterator>
#include <span>
#include <string>
#include <string_view>

namespace {

using prvsly::test::Check;

constexpr const char *kName = "wifi config";

/// The card's template, relative to the source tree's root, where the host tests run.
constexpr const char *kTemplatePath = "card/wpa_supplicant.conf.example";

/**
 * @brief The card's template as it ships, comments included.
 * @return The text of `kTemplatePath`; empty if the file cannot be read, which fails the check that reads it.
 */
std::string TemplateText() {
  std::ifstream file(kTemplatePath, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

void TestParse() {
  const std::string shipped = TemplateText();
  const prvsly::WifiConfig read = prvsly::ParseWifiConfig(shipped);
  Check(read.name == "your-network-name" && read.password == "your-network-password" && read.country == "US", kName,
        "the card's template gives its name, password and country, past the comments around them");
  const prvsly::WifiConfig none = prvsly::ParseWifiConfig("");
  Check(none.name.empty() && none.password.empty() && none.country == prvsly::kWifiCountryDefault, kName,
        "no file gives no network, and the country US, as the template has it");
  const prvsly::WifiConfig blanks = prvsly::ParseWifiConfig("  country=AT\r\nnetwork={\r\n  ssid=\"Br\"and\"\r\n\tpsk=\"secret password\"\r\n}\r\n");
  Check(blanks.name == "Br\"and" && blanks.password == "secret password" && blanks.country == "AT", kName,
        "blanks before a key and Windows line ends are left out, and a name runs to its last quote, as Circle's WPA reads it");
  const prvsly::WifiConfig first = prvsly::ParseWifiConfig(
      "network={\n\tssid=\"Open\"\n\tkey_mgmt=NONE\n}\nnetwork={\n\tssid=\"Other\"\n\tpsk=\"not this one\"\n}\ncountry=CH\n");
  Check(first.name == "Open" && first.password.empty() && first.country == "CH", kName,
        "the first network's name and password alone, and the country wherever it stands");
  const prvsly::WifiConfig unquoted = prvsly::ParseWifiConfig("ssid=\"Cut\nnetwork={\npsk=plain  \n");
  Check(unquoted.name == "Cut" && unquoted.password == "plain", kName,
        "a value without a closing quote, or without quotes, runs to its line's end without the blanks after it");
}

void TestFormat() {
  std::array<char, prvsly::kWifiConfigBytesMax> text{};
  const std::size_t secure =
      prvsly::FormatWifiConfig({.name = "Brandst\xC3\xA4tter", .password = "secret password", .country = "AT"}, text);
  Check(std::string_view{text.data(), secure} ==
            "country=AT\n\nnetwork={\n\tssid=\"Brandst\xC3\xA4tter\"\n\tpsk=\"secret password\"\n\tkey_mgmt=WPA-PSK\n}\n",
        kName, "a secure network is written with its password and WPA-PSK, as the card's template has it");
  const std::size_t open = prvsly::FormatWifiConfig({.name = "Bodensee-Gast", .password = "", .country = "AT"}, text);
  Check(std::string_view{text.data(), open} == "country=AT\n\nnetwork={\n\tssid=\"Bodensee-Gast\"\n\tkey_mgmt=NONE\n}\n", kName,
        "an open one without a password and with no key management");
  const prvsly::WifiConfig back = prvsly::ParseWifiConfig({text.data(), open});
  Check(back.name == "Bodensee-Gast" && back.password.empty() && back.country == "AT", kName, "and what is written reads back the same");
  std::array<char, 8> small{};
  Check(prvsly::FormatWifiConfig({.name = "Bodensee-Gast", .country = "AT"}, small) == 0, kName,
        "a file that doesn't fit its buffer is not written");
  const std::string longest_name(prvsly::kSsidBytesMax, 'n');
  const std::string longest_password(prvsly::kWifiPasswordBytesMax, 'p');
  Check(prvsly::FormatWifiConfig({.name = longest_name, .password = longest_password, .country = "AT"}, text) != 0, kName,
        "the longest name and password fit the file's buffer");
}

/** @brief WPA's key as 64 hexadecimal digits is written without quotes, and reads back as it was. */
void TestKey() {
  const std::string key = std::string(32, 'a') + std::string(32, '9');
  Check(prvsly::IsWifiKey(key) && prvsly::IsWifiKey(std::string(64, 'F')) && !prvsly::IsWifiKey(std::string(63, 'a')) &&
            !prvsly::IsWifiKey(std::string(63, 'a') + "g") && !prvsly::IsWifiKey(""),
        kName, "a key is exactly 64 hexadecimal digits, in either case");
  std::array<char, prvsly::kWifiConfigBytesMax> text{};
  const std::size_t written = prvsly::FormatWifiConfig({.name = "Home", .password = key, .country = "DE"}, text);
  Check(std::string_view{text.data(), written} == "country=DE\n\nnetwork={\n\tssid=\"Home\"\n\tpsk=" + key + "\n\tkey_mgmt=WPA-PSK\n}\n", kName,
        "a key is written without quotes, which Circle's WPA reads as the key itself");
  const prvsly::WifiConfig back = prvsly::ParseWifiConfig({text.data(), written});
  Check(back.password == key && prvsly::WifiConfigFault(back).empty(), kName, "and reads back as a key that can be written");
}

/** @brief Valid credential bytes survive formatting and parsing unchanged. */
void TestByteIdentity() {
  const std::array<prvsly::WifiConfig, 4> configs{{
      {.name = R"(Quote " and \slash)", .password = R"(secret "\path)", .country = "AT"},
      {.name = std::string_view{"Tab\tName", 8}, .password = "eight or more", .country = "CH"},
      {.name = "Brandst\xC3\xA4tter", .password = "pass\xC3\xA4 word", .country = "DE"},
      {.name = std::string_view{"Invalid\xFF", 8}, .password = std::string_view{"pass\xFF word", 10}, .country = "US"},
  }};
  std::array<char, prvsly::kWifiConfigBytesMax> text{};
  bool round_trip = true;
  for (const prvsly::WifiConfig &config : configs) {
    const std::size_t written = prvsly::FormatWifiConfig(config, text);
    const prvsly::WifiConfig back = prvsly::ParseWifiConfig({text.data(), written});
    round_trip = round_trip && written != 0 && back.name == config.name && back.password == config.password && back.country == config.country;
  }
  Check(round_trip, kName, "quotes, backslashes, tabs, UTF-8 and non-UTF-8 bytes keep their identity through the file");
}

void TestFault() {
  const std::string longest_name(prvsly::kSsidBytesMax, 'n');
  const std::string shortest(prvsly::kWifiPasswordBytesMin, 'p');
  const std::string longest(prvsly::kWifiPasswordBytesMax, 'p');
  Check(prvsly::WifiConfigFault({.name = "Home", .password = shortest, .country = "AT"}).empty() &&
            prvsly::WifiConfigFault({.name = longest_name, .password = longest, .country = "AT"}).empty() &&
            prvsly::WifiConfigFault({.name = "Home", .password = "", .country = "AT"}).empty(),
        kName, "a name with a password of 8 to 63 bytes, or with none, can be written");
  Check(!prvsly::WifiConfigFault({.name = "", .password = shortest, .country = "AT"}).empty() &&
            !prvsly::WifiConfigFault({.name = longest_name + "n", .country = "AT"}).empty(),
        kName, "no name, or one longer than 32 bytes, cannot");
  Check(!prvsly::WifiConfigFault({.name = std::string_view{"Home\0Net", 8}, .country = "AT"}).empty() &&
            !prvsly::WifiConfigFault({.name = "Home\nNet", .country = "AT"}).empty() &&
            !prvsly::WifiConfigFault({.name = "Home\rNet", .country = "AT"}).empty(),
        kName, "a name with a NUL or line break cannot change the file's structure");
  Check(!prvsly::WifiConfigFault({.name = "Home", .password = shortest.substr(1), .country = "AT"}).empty() &&
            !prvsly::WifiConfigFault({.name = "Home", .password = longest + "p", .country = "AT"}).empty(),
        kName, "nor a password of 7 bytes or of 64, which Circle's WPA refuses");
  bool controls_rejected = true;
  for (unsigned byte = 0; byte < 32; ++byte) {
    std::string password{"password"};
    password.front() = static_cast<char>(byte);
    controls_rejected = controls_rejected && !prvsly::WifiConfigFault({.name = "Home", .password = password, .country = "AT"}).empty();
  }
  std::string delete_password{"password"};
  delete_password.front() = static_cast<char>(127);
  Check(controls_rejected && !prvsly::WifiConfigFault({.name = "Home", .password = delete_password, .country = "AT"}).empty(), kName,
        "every WPA control byte, including NUL, tabs, line breaks and delete, rejects a password");
  Check(!prvsly::WifiConfigFault({.name = "Home", .country = "A"}).empty() &&
            !prvsly::WifiConfigFault({.name = "Home", .country = "ATX"}).empty() &&
            !prvsly::WifiConfigFault({.name = "Home", .country = ""}).empty(),
        kName, "nor a country of other than two letters");
  Check(!prvsly::WifiConfigFault({.name = "Home", .country = "at"}).empty() &&
            !prvsly::WifiConfigFault({.name = "Home", .country = "A1"}).empty() &&
            !prvsly::WifiConfigFault({.name = "Home", .country = std::string_view{"\xC3\x84", 2}}).empty(),
        kName, "the country is exactly two ASCII capital letters");
}

}  // namespace

int main() {
  TestParse();
  TestFormat();
  TestKey();
  TestByteIdentity();
  TestFault();
  return prvsly::test::Finish();
}
