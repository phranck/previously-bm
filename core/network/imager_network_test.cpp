//
// imager_network_test.cpp
//
// Tests the reading of the Wi-Fi network Raspberry Pi Imager wrote onto a
// card (core/network/imager_network.hpp): network-config as Imager 2 writes
// it, with a password, for an open and for a hidden network, and with YAML's
// escapes in the name; as Imager 1 writes it, with WPA's key and the country
// from the command line; and the files that name no network.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/network/imager_network.hpp"

#include "core/testing/check.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace {

using prvsly::ImagerWifi;
using prvsly::test::Check;

constexpr const char *kName = "imager network";

/// network-config as Imager 2.0.12 writes it for a network with a password
/// and a country (`generateCloudInitNetworkConfig()`).
constexpr std::string_view kImager2 =
    "network:\n"
    "  version: 2\n"
    "  ethernets:\n"
    "    eth0:\n"
    "      dhcp4: true\n"
    "      dhcp6: true\n"
    "      optional: true\n"
    "  wifis:\n"
    "    wlan0:\n"
    "      dhcp4: true\n"
    "      regulatory-domain: \"AT\"\n"
    "      access-points:\n"
    "        \"Brandst\xC3\xA4tter\":\n"
    "          password: \"secret password\"\n"
    "      optional: true\n";

/// The same for an open, hidden network without a country.
constexpr std::string_view kImager2Open =
    "network:\n"
    "  version: 2\n"
    "  wifis:\n"
    "    wlan0:\n"
    "      dhcp4: true\n"
    "      access-points:\n"
    "        \"Bodensee-Gast\":\n"
    "          hidden: true\n"
    "          auth:\n"
    "            key-management: none\n"
    "      optional: true\n";

/// network-config as Imager 1.9.6 writes it (`OptionsPopup.qml`), with WPA's key in place of the password.
constexpr std::string_view kImager1 =
    "version: 2\n"
    "wifis:\n"
    "  renderer: networkd\n"
    "  wlan0:\n"
    "    dhcp4: true\n"
    "    optional: true\n"
    "    access-points:\n"
    "      \"Home\":\n"
    "        password: \"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\"\n"
    "        hidden: true\n";

void TestImager2() {
  const std::optional<ImagerWifi> read = ImagerWifi::Read(kImager2, "DE");
  Check(read && read->Config().name == "Brandst\xC3\xA4tter" && read->Config().password == "secret password" &&
            read->Config().country == "AT",
        kName, "Imager 2's file gives the name, the password and its own country over the command line's");
  const std::optional<ImagerWifi> open = ImagerWifi::Read(kImager2Open, "");
  Check(open && open->Config().name == "Bodensee-Gast" && open->Config().password.empty() &&
            open->Config().country == prvsly::kWifiCountryDefault,
        kName, "an open network has no password, and without any country the Wi-Fi file's default holds");
  Check(open && prvsly::WifiConfigFault(open->Config()).empty() && read && prvsly::WifiConfigFault(read->Config()).empty(), kName,
        "both can be written as the Wi-Fi file");
}

void TestImager1() {
  const std::optional<ImagerWifi> read = ImagerWifi::Read(kImager1, "CH");
  Check(read && read->Config().name == "Home" && prvsly::IsWifiKey(read->Config().password) && read->Config().country == "CH" &&
            prvsly::WifiConfigFault(read->Config()).empty(),
        kName, "Imager 1's file gives the name and WPA's key, and the country comes from the command line");
}

void TestEscapes() {
  const std::string text = "access-points:\n  \"Quote \\\" back \\\\ tab \\t \\u00e4 \\xff\":\n    password: \"p\\\"ass word\"\n";
  const std::optional<ImagerWifi> read = ImagerWifi::Read(text, "");
  Check(read && read->Config().name == std::string_view{"Quote \" back \\ tab \t \xC3\xA4 \xFF"} && read->Config().password == "p\"ass word",
        kName, "YAML's escapes are read: a quote, a backslash, a tab, a code point as UTF-8, and a byte as itself");
  Check(!ImagerWifi::Read("access-points:\n  \"Bad \\q\":\n", "") && !ImagerWifi::Read("access-points:\n  \"Open:\n", ""), kName,
        "an escape YAML does not have, or a quote not closed, gives no network");
  const std::string long_name = "access-points:\n  \"" + std::string(prvsly::kSsidBytesMax + 1, 'n') + "\":\n";
  Check(!ImagerWifi::Read(long_name, ""), kName, "nor does a name longer than a network's");
}

void TestControlEscapes() {
  const std::optional<ImagerWifi> read =
      ImagerWifi::Read("access-points:\n\n  \"N\\xAB\":\n    password: \"a\\nb\\rc\\bd\\fe\\0f\"\n", "");
  Check(read && read->Config().name == std::string_view{"N\xAB"} && read->Config().password == std::string_view{"a\nb\rc\bd\fe\0f", 11}, kName,
        "a byte in upper case hexadecimal, a blank line, and the escapes of a line end, a carriage return, a backspace, a form feed and a NUL are read");
  const std::optional<ImagerWifi> plain = ImagerWifi::Read("access-points:\n  Home:\n    password: secret word \n", "");
  Check(plain && plain->Config().name == "Home" && plain->Config().password == "secret word", kName,
        "a value without quotes is read without the blanks around it");
  Check(!ImagerWifi::Read("access-points:\n  \"N\\xg1\":\n", "") && !ImagerWifi::Read("access-points:\n  \"N\\x4\":\n", "") &&
            !ImagerWifi::Read("access-points:\n  \"N\\", ""),
        kName, "an escape with a digit that is none, too few digits, or nothing after its backslash gives no network");
  Check(!ImagerWifi::Read("access-points:\n  \"Home\":\n    password: \"bad \\q\"\n", ""), kName,
        "nor does a password with an escape YAML does not have");
}

void TestNoNetwork() {
  Check(!ImagerWifi::Read("", "DE") && !ImagerWifi::Read("network:\n  version: 2\n  ethernets:\n    eth0:\n      dhcp4: true\n", "DE"), kName,
        "no file, or one without an access point, gives no network");
  const std::optional<ImagerWifi> windows = ImagerWifi::Read("access-points:\r\n  \"Home\":\r\n    password: \"secret password\"\r\n", "");
  Check(windows && windows->Config().name == "Home" && windows->Config().password == "secret password", kName,
        "Windows line ends are left out");
}

}  // namespace

int main() {
  TestImager2();
  TestImager1();
  TestEscapes();
  TestControlEscapes();
  TestNoNetwork();
  return prvsly::test::Finish();
}
