/**
 * @file first_start_card.hpp
 * @brief The start of a card Raspberry Pi Imager wrote from a release: the
 *        system it names, and the network that fetches it.
 *
 * Such a card holds `kFirstSystemFile` (`interface/admin-disks/known_systems.hpp`),
 * which names the system the person chose in the Imager. Until the system is
 * on the card, each start is a first start: before the network starts, the
 * Wi-Fi network the Imager wrote becomes the Wi-Fi file, or else Ethernet is
 * chosen (`core/network/first_start_network.hpp`), and the settings file keeps
 * the choice, which the screen is told (`shown_first_start.hpp`). Core 0 calls these at start, before any other core runs: the
 * kernel before the network starts, and the admin as it is made, which then
 * fetches the system (`admin::FirstStart`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_FIRST_START_CARD_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_FIRST_START_CARD_HPP_

#include "boards/raspberry-pi/settings/card_settings.hpp"
#include "interface/admin-disks/known_systems.hpp"

namespace prvsly {

/**
 * @brief The system the card's first start fetches.
 * @return The known system the first line of `kFirstSystemFile` names;
 *         `nullptr` without the file, and for a line that names no known
 *         system, which the log hears of.
 */
[[nodiscard]] const admin::KnownSystem *FirstStartSystem();

/**
 * @brief Chooses the first start's network and keeps it in the settings
 *        file, before the network starts.
 *
 * The Imager's `network-config` in the card's root and its country on the
 * command line (`cfg80211.ieee80211_regdom`) are read; the Wi-Fi file
 * (`PRVSLY_WIFI_CONFIG_PATH`) is written where the card has none, and the
 * network setting becomes `wifi` or `ethernet` as `ChooseFirstStartNetwork()`
 * says. The log names the choice, never the password.
 *
 * @param settings The Pi's settings, loaded.
 */
void PrepareFirstStartNetwork(CardSettings &settings);

/**
 * @brief Puts the first start's system and network for the screen
 *        (`PublishFirstStartSetting()` in `shown_first_start.hpp`), after
 *        `PrepareFirstStartNetwork()`: Wi-Fi with the name the Wi-Fi file
 *        holds where the network setting is `wifi`, Ethernet otherwise.
 * @param system The system the card names.
 * @param settings The Pi's settings, as `PrepareFirstStartNetwork()` left them.
 */
void ShowFirstStartSetting(const admin::KnownSystem &system, CardSettings &settings);

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_FIRST_START_CARD_HPP_
