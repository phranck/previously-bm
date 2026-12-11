/**
 * @file first_start_network.hpp
 * @brief The network a card's first start uses: the Wi-Fi network Raspberry
 *        Pi Imager wrote onto the card, or else Ethernet.
 *
 * A card the Imager wrote from a release names a system to fetch on its first
 * start (`kFirstSystemFile` in `interface/admin-disks/known_systems.hpp`), and
 * the fetch needs a network. With Wi-Fi settings in the Imager, the card holds
 * them in `network-config` (`imager_network.hpp`); they become the Wi-Fi file
 * and the network setting `wifi`. Without them, a card whose network is off
 * gets Ethernet. A card that holds its Wi-Fi file already keeps it and its
 * network setting, so a network chosen in the Control Board during a first start
 * that has to begin again stays chosen. Pure computation, so
 * `core/network/first_start_network_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NETWORK_FIRST_START_NETWORK_HPP_
#define PRVSLY_CORE_NETWORK_FIRST_START_NETWORK_HPP_

#include "core/network/imager_network.hpp"

#include <cstdint>
#include <optional>
#include <string_view>

namespace prvsly {

/** @brief The network setting the first start writes. */
enum class FirstStartMedium : std::uint8_t {
  kKeep,      ///< The setting stays as it is; the default.
  kEthernet,  ///< The setting becomes Ethernet.
  kWifi,      ///< The setting becomes Wi-Fi, with the network in `FirstStartNetwork::wifi` written as the Wi-Fi file.
};

/** @brief What the first start changes about the network before it starts. */
struct FirstStartNetwork {
  FirstStartMedium medium = FirstStartMedium::kKeep;  ///< The network setting; `kKeep` by default.
  std::optional<ImagerWifi> wifi;                     ///< The network to write as the Wi-Fi file, with `kWifi`; none by default.
};

/** @brief What the card holds that decides the first start's network. */
struct FirstStartCard {
  std::string_view network_config{};        ///< The text of the Imager's `network-config`; empty without the file, which is also the default.
  bool has_wifi_file = false;               ///< Whether the card holds the Wi-Fi file (`PRVSLY_WIFI_CONFIG_PATH`); `false` by default.
  bool network_off = true;                  ///< Whether the network setting is off, its default; `true` by default.
  std::string_view command_line_country{};  ///< The country `cmdline.txt` names with `cfg80211.ieee80211_regdom`; empty by default.
};

/**
 * @brief Chooses the first start's network.
 *
 * Without a Wi-Fi file, the Imager's network becomes it, where
 * `network-config` names one that can be written (`WifiConfigFault()`).
 * Otherwise a card whose network is off gets Ethernet, and any other keeps
 * its setting.
 *
 * @param card What the card holds.
 * @return The setting and the network to write.
 */
[[nodiscard]] FirstStartNetwork ChooseFirstStartNetwork(const FirstStartCard &card);

}  // namespace prvsly

#endif  // PRVSLY_CORE_NETWORK_FIRST_START_NETWORK_HPP_
