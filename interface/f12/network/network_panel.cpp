/**
 * @file network_panel.cpp
 * @brief The Network panel beyond its values: see `network_panel.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/network/network_panel.hpp"

#include "core/text/text_line.hpp"
#include "host/admin.h"
#include "host/log.h"
#include "host/settings.h"
#include "interface/admin-frame/start_guard.hpp"
#include "interface/f12/menu_picture.hpp"
#include "interface/f12/menu_settings.hpp"
#include "interface/f12/wifi_file.hpp"

#include <algorithm>
#include <string_view>

namespace prvsly::f12 {

namespace {

/// Why a connection set to Wi-Fi stays as it was when the card took no Wi-Fi
/// file, as a clause for the log, as `WifiFault()` gives its own.
constexpr std::string_view kWifiFileUnwritten = "its file could not be written";

}  // namespace

void NetworkPanel::Show(MenuValues &values) {
  m_Saved = ParseWifiConfig(ReadWifiFile(m_pWifiPath, m_WifiFile));
  m_bWifiChanged = false;
  m_bConnectionChanged = false;
  // The counter is read from the card only where the admin is wanted, since
  // it keeps nothing off otherwise.
  const bool admin_on = prvsly_setting_on(prvsly_setting_text(PRVSLY_SETTING_ADMIN, nullptr), PRVSLY_SETTING_ADMIN_DEFAULT);
  ShowNetworkSettings({.connection = prvsly_setting_text(PRVSLY_SETTING_NETWORK, PRVSLY_SETTING_NETWORK_DEFAULT),
                       .web_ui = admin_on,
                       .admin_held_off = admin_on && admin::HeldOffByStarts(admin_on, prvsly_admin_starts()),
                       .admin_address = prvsly_setting_on(prvsly_setting_text(PRVSLY_SETTING_ADMIN_ADDRESS, nullptr),
                                                          PRVSLY_SETTING_ADMIN_ADDRESS_DEFAULT),
                       .utcp = prvsly_setting_on(prvsly_setting_text(PRVSLY_SETTING_UTCP, nullptr), PRVSLY_SETTING_UTCP_DEFAULT),
                       .time_zone = prvsly_setting_int(PRVSLY_SETTING_TIMEZONE, PRVSLY_SETTING_TIMEZONE_DEFAULT),
                       .wifi = m_Saved},
                      values);
  m_bWebUiShown = values.On(Setting::WebUi);
  ShowNetworks(Listed(), values);
}

void NetworkPanel::Scan(MenuValues &values) {
  std::array<prvsly_wifi_network, kNetworksMax> found{};
  const int count = prvsly_wifi_scan(found.data(), static_cast<int>(found.size()));
  if (count < 0) {
    prvsly_log("F12 menu: Wi-Fi is not running, so the scan finds no networks");
  }
  const auto heard_count = static_cast<std::size_t>(std::clamp(count, 0, static_cast<int>(found.size())));
  const std::span<prvsly_wifi_network> heard = std::span{found}.first(heard_count);
  OrderNetworks(heard);
  m_Networks = found;
  m_nListed = std::min(heard.size(), PanelListRowsInView(PanelId::Network, Setting::WifiNetwork));
  ShowNetworks(Listed(), values);
}

void NetworkPanel::Follow(Setting changed, MenuValues &values) {
  FollowNetworkChange(changed, values, Listed(), m_Saved);
  switch (changed) {
    case Setting::Connection:
      m_bConnectionChanged = true;
      break;
    case Setting::WifiNetwork:
      m_bConnectionChanged = true;
      m_bWifiChanged = true;
      break;
    case Setting::WifiName:
    case Setting::WifiPassword:
    case Setting::WifiCountry:
      m_bWifiChanged = true;
      break;
    default:
      break;
  }
}

const char *NetworkPanel::Write(const MenuValues &values) {
  if (AdminStartsToReset(m_bWebUiShown, values) && prvsly_admin_reset_starts() == 0) {
    prvsly_log("F12 menu: " PRVSLY_ADMIN_STARTS_FILE " could not be written");
  }
  std::string_view fault = WifiFault(values, Listed());
  if (m_bWifiChanged) {
    m_bWifiChanged = false;
    TextLine line;
    if (!fault.empty()) {
      line << "F12 menu: " << m_pWifiPath << " is not written: " << fault;
      prvsly_log(line.CString());
    } else if (!WriteWifiFile(m_pWifiPath, ChosenWifiConfig(values))) {
      line << "F12 menu: " << m_pWifiPath << " could not be written";
      prvsly_log(line.CString());
      // The card holds the old file, another network or none, so the
      // connection must not turn to Wi-Fi on it.
      fault = kWifiFileUnwritten;
    }
  }
  if (!m_bConnectionChanged) {
    return nullptr;
  }
  m_bConnectionChanged = false;
  const char *connection = ConnectionToWrite(values, Listed());
  if (connection != nullptr && (fault.empty() || std::string_view{connection} != PRVSLY_NETWORK_WIFI)) {
    return connection;
  }
  TextLine line;
  line << "F12 menu: the connection stays as it was, as Wi-Fi could not join: " << fault;
  prvsly_log(line.CString());
  return nullptr;
}

}  // namespace prvsly::f12
