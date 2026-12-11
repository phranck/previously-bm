/**
 * @file wifi_config.hpp
 * @brief The Wi-Fi file's text: the network's name, its password and the
 *        country, read from it and written into it.
 *
 * The Pi joins the network `wpa_supplicant.conf` names in the card's root
 * (`PRVSLY_WIFI_CONFIG_PATH` in `core/settings/settings.h`), which Circle's
 * WPA reads (`JoinWifi` in `boards/raspberry-pi/network/link.cpp`). The F12
 * menu's Network panel shows the name, the password and the country it reads
 * here and writes them back in the form of the card's template
 * (`card/wpa_supplicant.conf.example`). Pure computation, so
 * `core/network/wifi_config_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NETWORK_WIFI_CONFIG_HPP_
#define PRVSLY_CORE_NETWORK_WIFI_CONFIG_HPP_

#include <cstddef>
#include <span>
#include <string_view>

namespace prvsly {

/// The fewest bytes a Wi-Fi password has: `8`. Circle's WPA refuses a
/// shorter passphrase and the file with it (`wpa_config_parse_psk` in
/// `addon/wlan/hostap/wpa_supplicant/config.c`).
inline constexpr std::size_t kWifiPasswordBytesMin = 8;
/// The most bytes a Wi-Fi password has: `63`, WPA's longest passphrase,
/// which Circle's WPA holds to as well.
inline constexpr std::size_t kWifiPasswordBytesMax = 63;
/// The hexadecimal digits of WPA's key itself, which stands in place of a
/// password: `64`. Circle's WPA reads such a `psk` without quotes as the key
/// (`wpa_config_parse_psk` in `config.c`), and Raspberry Pi Imager 1 writes
/// the key so (`core/network/imager_network.hpp`).
inline constexpr std::size_t kWifiPskHexDigits = 64;
/// The ASCII capital letters of a country code: `2`. Circle's WPA refuses a
/// shorter one and the file with it (`wpa_config_process_country` in
/// `config.c`), and reads no more.
inline constexpr std::size_t kWifiCountryBytes = 2;
/// The country without a file or without a `country` line: `"US"`, as the
/// card's template (`card/wpa_supplicant.conf.example`) has it.
inline constexpr std::string_view kWifiCountryDefault = "US";
/// The most bytes of the file the Control Board reads and writes: `1024`, several
/// times what the longest file it writes takes, its longest name, password
/// and country (`wifi_config_test.cpp` writes it). A longer file, one edited
/// by hand with more networks, is read as far as this.
inline constexpr std::size_t kWifiConfigBytesMax = 1024;

/** @brief What the Wi-Fi file says: the network the Pi joins. */
struct WifiConfig {
  /// The network's name as `1` to `kSsidBytesMax` raw bytes
  /// (`core/network/wifi_scan.hpp`), without NUL or a line break. It need not
  /// be valid UTF-8. Empty, the default, means no network.
  std::string_view name{};
  /// Its password, empty for an open network or `kWifiPasswordBytesMin` to
  /// `kWifiPasswordBytesMax` bytes without the control bytes Circle's WPA
  /// rejects, or WPA's key as `kWifiPskHexDigits` hexadecimal digits. Empty
  /// by default.
  std::string_view password{};
  /// The country whose rules the channels follow, `kWifiCountryBytes` ASCII
  /// capital letters such as `"AT"`; `kWifiCountryDefault` by default.
  std::string_view country = kWifiCountryDefault;
};

/**
 * @brief Reads the Wi-Fi file's text.
 *
 * Each line is a key, `=` and its value, blanks before the key left out. The
 * name (`ssid`) and the password (`psk`) are the first network's, the lines
 * up to its `}`; the country is the last `country` line's, wherever it
 * stands. A value in quotes runs to the line's last quote, as Circle's WPA
 * reads it (`wpa_config_parse_string` in `src/utils/common.c`); one without
 * a closing quote, or without quotes, to the line's end, blanks after it
 * left out. Quotes and backslashes inside a quoted value stay literal bytes.
 *
 * @param text The file's text, any; empty for no file.
 * @return What it says, its views into @p text; no name or password where it
 *         names none, and `kWifiCountryDefault` where it names no country.
 */
[[nodiscard]] WifiConfig ParseWifiConfig(std::string_view text);

/**
 * @brief Why a Wi-Fi file cannot be written as it stands, so the Pi would
 *        not join its network.
 * @param config The name, password and country.
 * @return Empty where it can be written; otherwise what is wrong, as a clause
 *         for the log: no name, one longer than `kSsidBytesMax` bytes, or one
 *         with NUL or a line break; a password neither empty, nor of
 *         `kWifiPasswordBytesMin` to `kWifiPasswordBytesMax` bytes, nor a key
 *         (`IsWifiKey()`), or one with a control byte Circle's WPA rejects; or
 *         a country other than
 *         `kWifiCountryBytes` ASCII capital letters.
 */
[[nodiscard]] std::string_view WifiConfigFault(const WifiConfig &config);

/**
 * @brief Whether a password is WPA's key itself rather than a passphrase.
 * @param password Any text.
 * @return `true` for exactly `kWifiPskHexDigits` hexadecimal digits, in
 *         either case; `false` otherwise.
 */
[[nodiscard]] bool IsWifiKey(std::string_view password);

/**
 * @brief Writes the Wi-Fi file's text, in the form of the card's template:
 *        the country, then one network with its name and, with a password,
 *        the password and `key_mgmt=WPA-PSK`, or without one `key_mgmt=NONE`.
 *        A key (`IsWifiKey()`) is written without quotes, which is how
 *        Circle's WPA tells it from a passphrase.
 * @param config The name, password and country, as they are; the caller
 *        checks them first (`WifiConfigFault()`).
 * @param out Where the text goes, without a NUL; `kWifiConfigBytesMax` bytes
 *        hold every file a config that can be written gives.
 * @return The text's bytes; `0` where it doesn't fit, and then @p out holds
 *         nothing to use.
 */
std::size_t FormatWifiConfig(const WifiConfig &config, std::span<char> out);

}  // namespace prvsly

#endif  // PRVSLY_CORE_NETWORK_WIFI_CONFIG_HPP_
