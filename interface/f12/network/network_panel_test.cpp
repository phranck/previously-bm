//
// network_panel_test.cpp
//
// Tests the Network panel beyond its values (interface/f12/network/network_panel.hpp):
// what it shows as the menu opens, what a scan lists, and what it writes as the
// menu closes, the Wi-Fi file, the connection and the admin's start counter, and
// what it keeps as it was when Wi-Fi could not join.
//
//   make -f scripts/build/host_tests.mk test
//
// The board's calls, Previously's settings, the admin's start counter, the Wi-Fi
// scan and the log, are stood in for here. The Wi-Fi file is a real file in a
// folder of the test's own.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "interface/admin-frame/start_guard.hpp"
#include "interface/f12/menu_picture.hpp"
#include "interface/f12/menu_settings.hpp"
#include "interface/f12/network/network_panel.hpp"

#include <unistd.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::f12::MenuValues;
using prvsly::f12::NetworkPanel;
using prvsly::f12::Setting;
using prvsly::test::Check;

/// The connection radio buttons (`ConnectionChoice()`): Ethernet `1`, Wi-Fi `2`.
constexpr int kEthernetChoice = 1;
constexpr int kWifiChoice = 2;  ///< As `kEthernetChoice`.
/// A signal the panel calls strong, in dBm: `-40`.
constexpr int kStrong = -40;
/// A signal the panel calls weak, in dBm: `-80`.
constexpr int kWeak = -80;
/// A network that needs a password, as `prvsly_wifi_network::secure` says it.
constexpr int kSecure = 1;
/// The Wi-Fi file's text as the menu opens in most tests.
constexpr std::string_view kSavedFile = "country=AT\nnetwork={\n  ssid=\"Home\"\n  psk=\"homepassword\"\n}\n";
/// A password long enough for WPA.
constexpr std::string_view kGoodPassword = "cafepassword";
/// One too short for it, which `WifiFault()` refuses.
constexpr std::string_view kShortPassword = "short";

/** @brief What the board's calls answer, and what they were told. */
struct Board {
  std::map<std::string, std::string> settings;  ///< Previously's settings by key; none at the start.
  unsigned starts = 0;                          ///< The admin's start counter; `0` at the start.
  int reset_answer = 1;                         ///< What `prvsly_admin_reset_starts()` answers: `1` once written, `0` for a card that refused.
  int resets = 0;                               ///< How often the counter was reset; `0` at the start.
  bool wifi_running = true;                     ///< Whether a scan finds Wi-Fi running; `true` at the start.
  std::vector<prvsly_wifi_network> heard;       ///< What a scan hears, in the order it hears them; none at the start.
  std::vector<std::string> logged;              ///< The log's lines; none at the start.
};

/// The board the panel talks to; each test starts it anew (`Fresh()`).
Board s_Board;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): what the stand-ins below answer

}  // namespace

extern "C" {

const char *prvsly_setting_text(const char *name, const char *fallback) {
  const auto found = s_Board.settings.find(name);
  return found == s_Board.settings.end() ? fallback : found->second.c_str();
}

int prvsly_setting_int(const char * /*name*/, int fallback) { return fallback; }

unsigned prvsly_admin_starts(void) { return s_Board.starts; }

int prvsly_admin_reset_starts(void) {
  ++s_Board.resets;
  return s_Board.reset_answer;
}

int prvsly_wifi_scan(struct prvsly_wifi_network *networks, int max) {
  if (!s_Board.wifi_running) {
    return -1;
  }
  const int count = std::min(max, static_cast<int>(s_Board.heard.size()));
  std::copy_n(s_Board.heard.begin(), count, networks);
  return count;
}

void prvsly_log(const char *message) { s_Board.logged.emplace_back(message); }

}  // extern "C"

namespace {

/**
 * @brief A network as a scan gives it.
 * @param name Its name, at most `PRVSLY_WIFI_SSID_BYTES - 1` bytes.
 * @param signal Its signal in dBm.
 * @return The network, secure.
 */
prvsly_wifi_network Heard(std::string_view name, int signal) {
  prvsly_wifi_network network{};
  std::copy(name.begin(), name.end(), std::begin(network.ssid));
  network.ssid_length = static_cast<unsigned>(name.size());
  network.signal = signal;
  network.secure = kSecure;
  return network;
}

/** @brief A folder of the test's own, with the Wi-Fi file in it. */
class Card {
public:
  /** @brief Makes the folder; the file is not there yet. */
  Card() {
    std::array<char, kPatternBytes> pattern{"/tmp/network-panel-XXXXXX"};
    m_Folder = mkdtemp(pattern.data()) != nullptr ? pattern.data() : "/tmp";
    m_File = m_Folder + "/wpa_supplicant.conf";
  }
  Card(const Card &) = delete;
  Card &operator=(const Card &) = delete;
  Card(Card &&) = delete;
  Card &operator=(Card &&) = delete;

  /** @brief Removes the file and the folder. */
  ~Card() {
    std::remove(m_File.c_str());
    rmdir(m_Folder.c_str());
  }

  /** @brief The Wi-Fi file's path. @return It, as long as the card lives. */
  [[nodiscard]] const char *Path() const { return m_File.c_str(); }

  /** @brief Writes the Wi-Fi file. @param text What it holds. */
  void Write(std::string_view text) const {
    if (std::FILE *file = std::fopen(m_File.c_str(), "w")) {
      std::fwrite(text.data(), 1, text.size(), file);
      std::fclose(file);
    }
  }

  /** @brief Reads the Wi-Fi file. @return What it holds; empty without it. */
  [[nodiscard]] std::string Read() const {
    std::string text;
    if (std::FILE *file = std::fopen(m_File.c_str(), "r")) {
      std::array<char, kReadBytes> piece{};
      std::size_t got = 0;
      while ((got = std::fread(piece.data(), 1, piece.size(), file)) > 0) {
        text.append(piece.data(), got);
      }
      std::fclose(file);
    }
    return text;
  }

private:
  static constexpr std::size_t kPatternBytes = 32;  ///< Room for the folder's pattern and its NUL: `32`.
  static constexpr std::size_t kReadBytes = 256;    ///< What one read takes: `256` bytes.
  std::string m_Folder;                             ///< The folder; `/tmp` where it could not be made.
  std::string m_File;                               ///< The Wi-Fi file in it.
};

/** @brief Starts the board anew, with the connection Ethernet. */
void Fresh() {
  s_Board = Board{};
  s_Board.settings[PRVSLY_SETTING_NETWORK] = PRVSLY_NETWORK_ETHERNET;
}

/**
 * @brief Whether the log holds a line with some text.
 * @param text What the line holds.
 * @return `true` if one does.
 */
bool Logged(std::string_view text) {
  return std::any_of(s_Board.logged.begin(), s_Board.logged.end(),
                     [text](const std::string &line) { return line.find(text) != std::string::npos; });
}

void TestTheMenuOpensOnTheSettingsAndTheFile() {
  const char *name = "show";
  Fresh();
  Card card;
  card.Write(kSavedFile);
  NetworkPanel panel(card.Path());
  MenuValues values;
  panel.Show(values);
  Check(values.Choice(Setting::Connection) == kEthernetChoice && values.On(Setting::WebUi), name,
        "the connection and the web UI are the settings'");
  Check(values.Text(Setting::WifiName) == "Home" && values.Text(Setting::WifiPassword) == "homepassword" &&
            values.Text(Setting::WifiCountry) == "AT",
        name, "the name, password and country are the Wi-Fi file's");
  Check(panel.Write(values) == nullptr && card.Read() == kSavedFile && s_Board.logged.empty() && s_Board.resets == 0, name,
        "a menu that changed nothing writes nothing");
}

void TestTheCounterHoldsTheWebUiOffUntilItIsSwitchedOn() {
  const char *name = "admin starts";
  Fresh();
  s_Board.starts = prvsly::admin::kStartsLimit;
  Card card;
  NetworkPanel panel(card.Path());
  MenuValues values;
  panel.Show(values);
  Check(!values.On(Setting::WebUi), name, "an admin the counter keeps off shows its switch off");
  values.SetOn(Setting::WebUi, true);
  static_cast<void>(panel.Write(values));
  Check(s_Board.resets == 1 && s_Board.logged.empty(), name, "switching it on sets the counter back as the menu closes");
  s_Board.reset_answer = 0;
  panel.Show(values);
  values.SetOn(Setting::WebUi, true);
  static_cast<void>(panel.Write(values));
  Check(Logged(PRVSLY_ADMIN_STARTS_FILE " could not be written"), name, "and the log hears of a counter the card did not take");
}

void TestAScanWithoutWifiListsNothing() {
  const char *name = "scan off";
  Fresh();
  s_Board.wifi_running = false;
  Card card;
  NetworkPanel panel(card.Path());
  MenuValues values;
  panel.Scan(values);
  Check(panel.Listed().empty() && Logged("Wi-Fi is not running"), name, "the log hears that Wi-Fi isn't running");
}

void TestAScanListsTheStrongestFirstAndNoMoreThanTheListShows() {
  const char *name = "scan";
  Fresh();
  for (std::size_t index = 0; index < prvsly::f12::kNetworksMax; ++index) {
    s_Board.heard.push_back(Heard("weak", kWeak));
  }
  s_Board.heard.push_back(Heard("strong", kStrong));
  Card card;
  NetworkPanel panel(card.Path());
  MenuValues values;
  panel.Scan(values);
  const std::size_t rows = prvsly::f12::PanelListRowsInView(prvsly::f12::PanelId::Network, Setting::WifiNetwork);
  Check(panel.Listed().size() == std::min(rows, prvsly::f12::kNetworksMax), name, "as many as the list shows");
  Check(!panel.Listed().empty() && prvsly::f12::NetworkName(panel.Listed().front()) == "weak", name,
        "a scan takes kNetworksMax networks, in the order heard, and orders those");
}

void TestANetworkChosenFromTheListIsJoined() {
  const char *name = "choose";
  Fresh();
  s_Board.heard.push_back(Heard("Cafe", kWeak));
  s_Board.heard.push_back(Heard("Home", kStrong));
  Card card;
  card.Write(kSavedFile);
  NetworkPanel panel(card.Path());
  MenuValues values;
  panel.Show(values);
  panel.Scan(values);
  values.SetChoice(Setting::WifiNetwork, 0);
  panel.Follow(Setting::WifiNetwork, values);
  Check(values.Text(Setting::WifiName) == "Home" && values.Text(Setting::WifiPassword) == "homepassword" &&
            values.Choice(Setting::Connection) == kWifiChoice,
        name, "the strongest is Home, which keeps the file's password, and the connection turns to Wi-Fi");
  const char *connection = panel.Write(values);
  Check(connection != nullptr && std::string_view{connection} == PRVSLY_NETWORK_WIFI, name, "the connection is written as Wi-Fi");
  Check(card.Read().find("ssid=\"Home\"") != std::string::npos, name, "and the Wi-Fi file names the network");
}

void TestATypedNetworkThatCanBeJoinedIsWritten() {
  const char *name = "typed";
  Fresh();
  Card card;
  NetworkPanel panel(card.Path());
  MenuValues values;
  panel.Show(values);
  Check(values.SetText(Setting::WifiName, "Cafe") && values.SetText(Setting::WifiPassword, kGoodPassword), name, "the entries take the text");
  panel.Follow(Setting::WifiName, values);
  panel.Follow(Setting::WifiPassword, values);
  values.SetChoice(Setting::Connection, kWifiChoice);
  panel.Follow(Setting::Connection, values);
  const char *connection = panel.Write(values);
  Check(connection != nullptr && std::string_view{connection} == PRVSLY_NETWORK_WIFI, name, "the connection is written as Wi-Fi");
  Check(card.Read().find("psk=\"cafepassword\"") != std::string::npos, name, "and the file holds the password");
  Check(panel.Write(values) == nullptr, name, "and nothing counts as changed afterwards");
}

void TestAWifiThatCannotJoinKeepsTheConnectionAsItWas() {
  const char *name = "fault";
  Fresh();
  Card card;
  card.Write(kSavedFile);
  NetworkPanel panel(card.Path());
  MenuValues values;
  panel.Show(values);
  Check(values.SetText(Setting::WifiPassword, kShortPassword), name, "the entry takes the text");
  panel.Follow(Setting::WifiPassword, values);
  values.SetChoice(Setting::Connection, kWifiChoice);
  panel.Follow(Setting::Connection, values);
  Check(panel.Write(values) == nullptr && card.Read() == kSavedFile, name, "neither the file nor the connection is taken");
  Check(Logged("is not written") && Logged("the connection stays as it was"), name, "and the log says why");
}

void TestEthernetIsTakenThoughTheWifiCouldNotJoin() {
  const char *name = "ethernet";
  Fresh();
  s_Board.settings[PRVSLY_SETTING_NETWORK] = PRVSLY_NETWORK_WIFI;
  Card card;
  NetworkPanel panel(card.Path());
  MenuValues values;
  panel.Show(values);
  Check(values.SetText(Setting::WifiPassword, kShortPassword), name, "the entry takes the text");
  panel.Follow(Setting::WifiPassword, values);
  values.SetChoice(Setting::Connection, kEthernetChoice);
  panel.Follow(Setting::Connection, values);
  const char *connection = panel.Write(values);
  Check(connection != nullptr && std::string_view{connection} == PRVSLY_NETWORK_ETHERNET, name, "only Wi-Fi is held back");
}

void TestAFileTheCardRefusesKeepsTheConnectionAsItWas() {
  const char *name = "unwritten";
  Fresh();
  NetworkPanel panel("/nonexistent-folder/wpa_supplicant.conf");
  MenuValues values;
  panel.Show(values);
  Check(values.SetText(Setting::WifiName, "Cafe") && values.SetText(Setting::WifiPassword, kGoodPassword), name, "the entries take the text");
  panel.Follow(Setting::WifiName, values);
  values.SetChoice(Setting::Connection, kWifiChoice);
  panel.Follow(Setting::Connection, values);
  Check(panel.Write(values) == nullptr && Logged("could not be written") && Logged("its file could not be written"), name,
        "the connection does not turn to Wi-Fi on a card that holds no file for it");
}

}  // namespace

int main() {
  TestTheMenuOpensOnTheSettingsAndTheFile();
  TestTheCounterHoldsTheWebUiOffUntilItIsSwitchedOn();
  TestAScanWithoutWifiListsNothing();
  TestAScanListsTheStrongestFirstAndNoMoreThanTheListShows();
  TestANetworkChosenFromTheListIsJoined();
  TestATypedNetworkThatCanBeJoinedIsWritten();
  TestAWifiThatCannotJoinKeepsTheConnectionAsItWas();
  TestEthernetIsTakenThoughTheWifiCouldNotJoin();
  TestAFileTheCardRefusesKeepsTheConnectionAsItWas();
  return prvsly::test::Finish();
}
