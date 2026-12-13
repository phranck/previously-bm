/**
 * @file first_start_card.hpp
 * @brief What a card Raspberry Pi Imager wrote asks of the first start: the
 *        network the person chose and the keyboard layout the Cockpit types
 *        with.
 *
 * A card's first start is a start where the card holds no settings file yet
 * (`CardSettings::FileFound()`), so the first save of a setting ends it. The
 * kernel calls both functions then, before the network starts: the Wi-Fi
 * network the Imager wrote becomes the Wi-Fi file, or else Ethernet is chosen
 * (`core/network/first_start_network.hpp`), and the settings file keeps the
 * choice and the keyboard layout. Core 0 calls them at start, before any
 * other core runs.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_FIRST_START_CARD_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_FIRST_START_CARD_HPP_

#include "boards/raspberry-pi/settings/card_settings.hpp"

namespace prvsly {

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
 * @brief Keeps the keyboard layout the Imager wrote as the `keyboard`
 *        setting (`PRVSLY_SETTING_KEYBOARD`), where the settings have none,
 *        so a layout chosen in the Cockpit since stays.
 *
 * The Imager's `user-data` in the card's root is read
 * (`input::ImagerKeyboard`). A layout the Cockpit has is kept; one it does
 * not have is kept as U.S., and the log names it. Without one in the file
 * nothing is kept, and the menu types as U.S., the default.
 *
 * @param settings The Pi's settings, loaded.
 */
void PrepareFirstStartKeyboard(CardSettings &settings);

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_FIRST_START_CARD_HPP_
