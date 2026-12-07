//
// first_start_network_test.cpp
//
// Tests the choice of the first start's network
// (core/network/first_start_network.hpp): the Imager's Wi-Fi network on a
// card without a Wi-Fi file, Ethernet on a card without one whose network is
// off, and a card's own Wi-Fi file and setting kept.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/network/first_start_network.hpp"

#include "core/testing/check.hpp"

#include <string_view>

namespace {

using prvsly::ChooseFirstStartNetwork;
using prvsly::FirstStartMedium;
using prvsly::FirstStartNetwork;
using prvsly::test::Check;

constexpr const char *kName = "first start network";

/// network-config with a network, as Imager 2 writes it.
constexpr std::string_view kWithWifi = "network:\n  wifis:\n    wlan0:\n      regulatory-domain: \"AT\"\n      access-points:\n"
                                       "        \"Home\":\n          password: \"secret password\"\n";

/// network-config with a password WPA refuses: seven bytes.
constexpr std::string_view kShortPassword = "access-points:\n  \"Home\":\n    password: \"seven77\"\n";

void TestImagerWifi() {
  const FirstStartNetwork chosen = ChooseFirstStartNetwork({.network_config = kWithWifi, .has_wifi_file = false, .network_off = true});
  Check(chosen.medium == FirstStartMedium::kWifi && chosen.wifi && chosen.wifi->Config().name == "Home" &&
            chosen.wifi->Config().country == "AT",
        kName, "the Imager's network becomes the Wi-Fi file and the setting Wi-Fi");
  const FirstStartNetwork over_ethernet =
      ChooseFirstStartNetwork({.network_config = kWithWifi, .has_wifi_file = false, .network_off = false});
  Check(over_ethernet.medium == FirstStartMedium::kWifi, kName, "also where the setting named Ethernet");
}

void TestEthernet() {
  const FirstStartNetwork none = ChooseFirstStartNetwork({.network_config = "", .has_wifi_file = false, .network_off = true});
  Check(none.medium == FirstStartMedium::kEthernet && !none.wifi, kName, "without the Imager's network a card whose network is off gets Ethernet");
  const FirstStartNetwork refused =
      ChooseFirstStartNetwork({.network_config = kShortPassword, .has_wifi_file = false, .network_off = true});
  Check(refused.medium == FirstStartMedium::kEthernet && !refused.wifi, kName, "so does one whose network WPA would refuse");
}

void TestKept() {
  const FirstStartNetwork own = ChooseFirstStartNetwork({.network_config = kWithWifi, .has_wifi_file = true, .network_off = false});
  Check(own.medium == FirstStartMedium::kKeep && !own.wifi, kName, "a card with its own Wi-Fi file keeps it and its setting");
  const FirstStartNetwork own_off = ChooseFirstStartNetwork({.network_config = kWithWifi, .has_wifi_file = true, .network_off = true});
  Check(own_off.medium == FirstStartMedium::kEthernet && !own_off.wifi, kName,
        "and one whose network is off still gets Ethernet");
}

}  // namespace

int main() {
  TestImagerWifi();
  TestEthernet();
  TestKept();
  return prvsly::test::Finish();
}
