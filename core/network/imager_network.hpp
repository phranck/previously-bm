/**
 * @file imager_network.hpp
 * @brief The Wi-Fi network Raspberry Pi Imager wrote onto a card: its name,
 *        its password and the country, read from the cloud-init file
 *        `network-config` in the card's root.
 *
 * The release's Imager manifest names the customization format `cloudinit`
 * (`scripts/build/imager_manifest.py`), which every Imager since 1.x
 * accepts. With Wi-Fi set, the Imager writes `network-config` as netplan
 * YAML: Imager 2 in `CustomisationGenerator::generateCloudInitNetworkConfig()`
 * (`src/customization_generator.cpp` of rpi-imager v2.0.12), Imager 1 in
 * `OptionsPopup.qml`. Both write one access point under `access-points:`,
 * its name as a double-quoted key and its password as `password: "..."`,
 * and Imager 2 the country as `regulatory-domain: "DE"`. Imager 1, and
 * Imager 2 without a network name, put the country only on the command line
 * (`cfg80211.ieee80211_regdom=DE` in `cmdline.txt`), which the caller passes
 * in. Imager 2 writes the password as typed, Imager 1 as the 64 hexadecimal
 * digits of WPA's key, which `WifiConfig` takes as such.
 *
 * The file is read a line at a time, as the Imager writes it, without a YAML
 * library: the first access point's name and password and the first
 * `regulatory-domain` count, wherever the lines stand. A double-quoted value
 * takes YAML's escapes; `\xHH` gives the byte, as the Imager writes a name
 * that is not UTF-8 one byte at a time. Pure computation, so
 * `core/network/imager_network_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NETWORK_IMAGER_NETWORK_HPP_
#define PRVSLY_CORE_NETWORK_IMAGER_NETWORK_HPP_

#include "core/network/wifi_config.hpp"
#include "core/network/wifi_scan.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace prvsly {

/// The most bytes of `network-config` that are read: `4096`, many times what
/// the Imager writes for the longest name and password.
inline constexpr std::size_t kImagerNetworkBytesMax = 4096;

/** @brief The network the Imager wrote: its name, password and country, in
 *         buffers of their own. */
class ImagerWifi {
public:
  /**
   * @brief Reads `network-config`.
   * @param text The file's text, any; empty for no file.
   * @param command_line_country The country `cmdline.txt` names with
   *        `cfg80211.ieee80211_regdom`, used where the file names none; empty
   *        where it names none either, and then the country is
   *        `kWifiCountryDefault`.
   * @return The network; none where the file names no access point, or where
   *         its name or password is longer than a network's can be or holds an
   *         escape YAML does not have.
   */
  [[nodiscard]] static std::optional<ImagerWifi> Read(std::string_view text, std::string_view command_line_country);

  /**
   * @brief The network as the Wi-Fi file takes it.
   * @return Its name, password and country, views into this object, which the
   *         caller checks with `WifiConfigFault()` before writing them.
   */
  [[nodiscard]] WifiConfig Config() const;

private:
  std::array<char, kSsidBytesMax> m_Name{};             ///< The name's bytes; all `0` at the start.
  std::size_t m_nName = 0;                              ///< How many; `0` at the start.
  std::array<char, kWifiPskHexDigits> m_Password{};     ///< The password's bytes; all `0` at the start.
  std::size_t m_nPassword = 0;                          ///< How many; `0` at the start, an open network.
  std::array<char, kWifiCountryBytes> m_Country{};      ///< The country's letters; all `0` at the start.
  std::size_t m_nCountry = 0;                           ///< How many; `0` at the start, which `Config()` gives as `kWifiCountryDefault`.
};

}  // namespace prvsly

#endif  // PRVSLY_CORE_NETWORK_IMAGER_NETWORK_HPP_
