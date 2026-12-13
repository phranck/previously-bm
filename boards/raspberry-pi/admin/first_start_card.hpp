/**
 * @file first_start_card.hpp
 * @brief What a card Raspberry Pi Imager wrote asks of the first start: the
 *        network the person chose, the keyboard layout the Cockpit types
 *        with, the hostname the Pi is called and the admin's password.
 *
 * A card's first start is a start where the card holds no settings file yet
 * (`CardSettings::FileFound()`), so the first save of a setting ends it. The
 * kernel calls these functions then, before the network starts: the Wi-Fi
 * network the Imager wrote becomes the Wi-Fi file, or else Ethernet is chosen
 * (`core/network/first_start_network.hpp`), the settings file keeps the
 * choice, the keyboard layout and the hostname, and the password file keeps
 * the password line. Core 0 calls them at start, before any other core runs.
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

/**
 * @brief Keeps the hostname the Imager wrote as the `hostname` setting
 *        (`PRVSLY_SETTING_HOSTNAME`), where the settings have none, before
 *        the network starts and announces the name.
 *
 * The Imager's `user-data` in the card's root is read
 * (`ChooseFirstStartHostname()` in `core/network/first_start_hostname.hpp`).
 * A name that is a hostname (`prvsly_hostname_valid()`) is kept, and the log
 * names it. One that is none is not kept and never reaches the log, which
 * says only that the file's hostname is none; the Pi is called
 * `PRVSLY_SETTING_HOSTNAME_DEFAULT` then, as without a hostname in the file.
 * A hostname in `cmdline.txt` or the settings file stays, and nothing is
 * logged.
 *
 * @param settings The Pi's settings, loaded.
 */
void PrepareFirstStartHostname(CardSettings &settings);

/**
 * @brief Keeps the password line the Imager wrote as the admin's password
 *        (`kCardPasswordPath`), where the card has no password file, before
 *        the admin starts, so it asks for that password from its first
 *        request and shows no claim code.
 *
 * The Imager's `user-data` in the card's root is read
 * (`ChooseFirstStartPassword()` in `core/settings/first_start_password.hpp`).
 * A line the admin checks (`admin::KindOfImagerLine()`) becomes the password
 * file as it is, and the log names the kind of its hash. Without a line, with
 * one that cannot be read or with one of another hash or cost, no file is
 * written, the admin starts without a password and shows its claim code, and
 * the log says which of the three it was. A password file on the card stays,
 * and nothing is logged. The log never holds the line.
 */
void PrepareFirstStartPassword();

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_FIRST_START_CARD_HPP_
