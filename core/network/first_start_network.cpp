/**
 * @file first_start_network.cpp
 * @brief The network a card's first start uses: see
 *        `first_start_network.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/network/first_start_network.hpp"

namespace prvsly {

FirstStartNetwork ChooseFirstStartNetwork(const FirstStartCard &card) {
  if (!card.has_wifi_file) {
    std::optional<ImagerWifi> wifi = ImagerWifi::Read(card.network_config, card.command_line_country);
    if (wifi && WifiConfigFault(wifi->Config()).empty()) {
      return {.medium = FirstStartMedium::kWifi, .wifi = wifi};
    }
  }
  return {.medium = card.network_off ? FirstStartMedium::kEthernet : FirstStartMedium::kKeep, .wifi = std::nullopt};
}

}  // namespace prvsly
