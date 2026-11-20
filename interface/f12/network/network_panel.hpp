/**
 * @file network_panel.hpp
 * @brief The F12 menu's Network panel beyond its values: the Wi-Fi file as the
 *        menu opened, the networks a scan found, what the panel changed, and
 *        what it writes as the menu closes.
 *
 * The menu's turn (`interface/f12/front/menu_front.cpp`) holds one
 * `NetworkPanel` from one opening to the next. It shows the panel as the menu
 * opens (`NetworkPanel::Show()`), scans for Scan (`NetworkPanel::Scan()`),
 * hands it each changed value (`NetworkPanel::Follow()`), and has it write
 * what changed once the menu has closed (`NetworkPanel::Write()`). The values
 * themselves, and what they mean, are `interface/f12/menu_settings.hpp`'s.
 * Only the emulator's thread touches it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_NETWORK_NETWORK_PANEL_HPP_
#define PRVSLY_INTERFACE_F12_NETWORK_NETWORK_PANEL_HPP_

#include "core/network/wifi_config.hpp"
#include "core/settings/settings.h"
#include "host/networking.h"
#include "interface/f12/menu_structure.hpp"
#include "interface/f12/menu_values.hpp"

#include <array>
#include <cstddef>
#include <span>

namespace prvsly::f12 {

/// The most Wi-Fi networks a scan takes: `20`, more than the Network panel's
/// list shows (`PanelListRowsInView()`), which lists the strongest of them.
inline constexpr std::size_t kNetworksMax = 20;

/** @brief What the Network panel keeps besides its values, and what it does with the card and the Wi-Fi. */
class NetworkPanel {
public:
  /**
   * @brief A panel that has found no networks yet.
   * @param wifi_path The Wi-Fi file it reads and writes; `PRVSLY_WIFI_CONFIG_PATH`, the card's, by default. It outlives the panel.
   */
  explicit NetworkPanel(const char *wifi_path = PRVSLY_WIFI_CONFIG_PATH) noexcept : m_pWifiPath(wifi_path) {}

  /**
   * @brief Fills the panel's values, and the Administration panel's
   *        switches, as the menu opens: from Previously's own settings, the
   *        HTTP admin's start counter where the admin is wanted, and the
   *        Wi-Fi file, and its list from the last scan. Nothing counts as
   *        changed afterwards.
   * @param values Where they go (`ShowNetworkSettings()`, `ShowNetworks()`).
   */
  void Show(MenuValues &values);

  /**
   * @brief Looks for the Wi-Fi networks in reach, as Scan does, and lists the
   *        strongest of them, as many as the panel's list shows, the list
   *        standing on the one the name's entry says. The emulator waits
   *        meanwhile, the Pi's scan for 4 s (`prvsly_wifi_scan()`); the log
   *        hears of a Wi-Fi that isn't running, which only the connection
   *        Wi-Fi starts, after Previously restarts, and the list is then empty.
   * @param values Where the list goes.
   */
  void Scan(MenuValues &values);

  /**
   * @brief Takes a changed value: a network chosen from the list goes into the
   *        entries (`FollowNetworkChange()`), and a change of the connection,
   *        the network, its name, password or country is noted for `Write()`.
   * @param changed The value that changed; any other value is left alone.
   * @param values The values.
   */
  void Follow(Setting changed, MenuValues &values);

  /**
   * @brief Writes what the panel changed and the next start reads, as the
   *        menu closes: the Wi-Fi file where its name, password or country
   *        changed. Neither the file nor a connection set to Wi-Fi is taken
   *        where the Pi could not join the network they name (`WifiFault()`),
   *        or where the card took no file, so a Pi reached over Ethernet is
   *        still reached after it restarts. The HTTP admin's start counter is
   *        set back where the Administration panel's web UI was switched on
   *        (`AdminStartsToReset()`).
   *        The log hears of what was not written. Nothing counts as changed
   *        afterwards.
   * @param values The values, as the menu leaves them.
   * @return The `network` setting to save, as `ConnectionToWrite()` gives it,
   *         where the connection changed and may be taken; `nullptr` where it
   *         stays as it was.
   */
  [[nodiscard]] const char *Write(const MenuValues &values);

  /**
   * @brief The networks the panel lists.
   * @return The last scan's, the strongest first, at most as many as the list shows; none before the first scan.
   */
  [[nodiscard]] std::span<const prvsly_wifi_network> Listed() const { return std::span{m_Networks}.first(m_nListed); }

private:
  const char *m_pWifiPath;                                ///< The Wi-Fi file, from the constructor; never null.
  std::array<char, kWifiConfigBytesMax> m_WifiFile{};     ///< The Wi-Fi file's text as the menu opened, which `m_Saved` points into; empty at the start.
  WifiConfig m_Saved{};                                   ///< What the Wi-Fi file said as the menu opened, whose password a network of its name keeps; no network at the start.
  bool m_bWifiChanged = false;                            ///< Whether the name, password or country changed since `Show()`; `false` at the start and after `Write()`.
  bool m_bConnectionChanged = false;                      ///< Whether the connection changed since `Show()`; `false` at the start and after `Write()`.
  bool m_bWebUiShown = false;                             ///< Whether the web UI's switch was on as the menu opened, for `AdminStartsToReset()`; off at the start.
  std::array<prvsly_wifi_network, kNetworksMax> m_Networks{};  ///< The networks the last scan found, the strongest first; none at the start.
  std::size_t m_nListed = 0;                              ///< How many of `m_Networks` the list shows, from `0` to its rows; `0` at the start and after a scan that found none.
};

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_NETWORK_NETWORK_PANEL_HPP_
