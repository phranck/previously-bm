/**
 * @file link.cpp
 * @brief The Pi's way onto the network: see `link.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/network/link.hpp"

#include "boards/raspberry-pi/circle/core0_call.hpp"
#include "boards/raspberry-pi/circle/headers.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "boards/raspberry-pi/network/clock.hpp"
#include "boards/raspberry-pi/network/log_source.hpp"
#include "boards/raspberry-pi/network/name.hpp"
#include "boards/raspberry-pi/settings/card_settings.hpp"
#include "boards/raspberry-pi/storage/card.hpp"
#include "core/memory/span_at.hpp"
#include "core/settings/settings.h"
#include "core/text/text_line.hpp"

#include <circle/machineinfo.h>
#include <circle/sched/scheduler.h>
#include <circle/string.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <optional>

namespace prvsly {

namespace {

/// The Wi-Fi chip's firmware folder on the card: `"/firmware/"`. Wi-Fi
/// starts only with every file of `kWifiFirmware` in it, and Circle's Wi-Fi
/// driver loads them from it; without them the log says `"Wi-Fi firmware is
/// missing from /firmware/"`.
constexpr std::string_view kFirmwareFolder = "/firmware/";
/// The Wi-Fi network's settings on the card, `PRVSLY_WIFI_CONFIG_PATH`,
/// which is `"/wpa_supplicant.conf"`. Circle's WPA joins the network it
/// names; without it, or empty, Wi-Fi runs for scanning only.
constexpr std::string_view kWpaConfig = PRVSLY_WIFI_CONFIG_PATH;
/// The files the Wi-Fi chips of the Pi 4 and 5 need from the firmware
/// folder, each present and not empty: the 43455 of the Pi 4 B, the 43456
/// of the Pi 400 (Circle's `addon/wlan/ether4330.c`, chip `0x4345` revision
/// `9`), and on the Pi 5, 500 and 500+ the 43455's files under the board's
/// name (Circle's `addon/wlan/firmware/Makefile`). Each chip needs its
/// `.bin`, `.txt` and `.clm_blob`; the Pi 4's build asks for both chips'.
constexpr std::array kWifiFirmware = {
#if RASPPI >= 5
    std::string_view{"brcmfmac43455-sdio.raspberrypi,5-model-b.bin"},
    std::string_view{"brcmfmac43455-sdio.raspberrypi,5-model-b.txt"},
    std::string_view{"brcmfmac43455-sdio.raspberrypi,5-model-b.clm_blob"},
#else
    std::string_view{"brcmfmac43455-sdio.bin"},
    std::string_view{"brcmfmac43455-sdio.txt"},
    std::string_view{"brcmfmac43455-sdio.clm_blob"},
    std::string_view{"brcmfmac43456-sdio.bin"},
    std::string_view{"brcmfmac43456-sdio.txt"},
    std::string_view{"brcmfmac43456-sdio.clm_blob"},
#endif
};
/// An address that isn't one, which Circle shows before DHCP answered:
/// `"0.0.0.0"`. `NetworkAddress()` gives no address while the stack shows
/// it.
constexpr std::string_view kNoAddress = "0.0.0.0";
/// How long a scan listens: `4000` ms, 4 s. The menu waits this long for its
/// list; a longer scan hears more networks further off.
constexpr unsigned kScanMs = 4000;
/// How often a scan takes what the chip heard: every `100` ms, so `40`
/// looks a scan, each followed by a wait that lets Circle's tasks run.
constexpr unsigned kScanStepMs = 100;
/// The receive window every TCP connection of the stack offers, in segments
/// of 1460 bytes: `180`, which is 262,800 bytes. It is the largest window a
/// connection offers: the window shrinks by the data its reader has not taken
/// yet (`CTCPConnection::Receive()` in Circle's `lib/net/tcpconnection.cpp`),
/// so a reader slower than its peer holds the peer to one window of data that
/// waits. A download moves at most one window per round trip, so 64 KB over
/// a round trip of 30 ms is about 2 MB/s, and this window allows four times
/// that. A window above 65,535 bytes is offered with window scaling, and a
/// peer that does not answer it gets 65,535 bytes
/// (`CTCPConnection::SetReceiveWindow()`); Circle's own default is `10`,
/// 14,600 bytes. Circle's tasks run on core 0
/// once after each of its interrupts (`Kernel::Run()` in
/// `boards/raspberry-pi/kernel/pi_kernel.cpp`), and a peer sends at most one
/// window before the stack acknowledges it in the next run, so this window
/// is what an upload to the admin gets per run. Ethernet's receive ring
/// holds 256 frames on the Pi 4 (Circle's `lib/bcm54213.cpp`), more than
/// such a window, and 64 on the Pi 5 (`lib/macb.cpp`), fewer. A Pi 500
/// still fetches a system's archive at 4.2 to 4.8 MB/s with this window,
/// where 44 segments gave 1.3 MB/s (#784). The Wi-Fi chip's driver queues what it receives
/// without a limit (`addon/wlan/bcm4343.cpp`).
constexpr unsigned kTcpReceiveWindowSegments = 180;
/// The chip's command to start scanning: `"escan 3"`, which has Circle's
/// driver start a scan every `3` seconds until it is stopped
/// (`addon/wlan/ether4330.c`).
constexpr const char *kScanStart = "escan 3";
/// The chip's command to stop scanning: `"escan 0"`, as `kScanStart`'s
/// interval of `0`.
constexpr const char *kScanStop = "escan 0";

/** @brief Which network `StartNetwork()` chose from the card's `network` setting (`PRVSLY_SETTING_NETWORK`). */
enum class Medium {
  /// No network: `network` is `off` (`PRVSLY_NETWORK_OFF`, the default) or a
  /// value that names none. `Link::medium` starts with it, and
  /// `StartNetwork()` then starts no stack, so `CurrentNetworkState()` gives
  /// `NetworkState::Off`.
  None,
  /// `network` is `ethernet` (`PRVSLY_NETWORK_ETHERNET`): `StartNetwork()`
  /// starts Ethernet (`StartEthernet()`), and `CurrentNetworkState()` names a
  /// stack with an address `NetworkState::EthernetConnected`.
  Ethernet,
  /// `network` is `wifi` (`PRVSLY_NETWORK_WIFI`): `StartNetwork()` starts
  /// Wi-Fi (`StartWifi()`) and joins the network the card's
  /// `wpa_supplicant.conf` names (`JoinWifi()`), and `CurrentNetworkState()`
  /// names a stack with an address `NetworkState::WifiConnected`.
  Wifi,
};

// The network is set up once, by StartNetwork() on core 0 before any task
// or core 1 runs, and that is the only time Link::state is set. Core 0 owns
// the stack and its tasks afterwards. Calls from core 1 arrive through the
// blocking owner handoff, including the menu's address and scan requests.

/** @brief The one network's parts. */
struct Link {
  /// The network stack, once Ethernet or Wi-Fi started it; none at the
  /// start and after a failed start.
  std::optional<CNetSubSystem> stack;
  /// The Wi-Fi chip, when Wi-Fi was chosen and started; none otherwise,
  /// and `ScanWifi()` then answers `-1`.
  std::optional<CBcm4343Device> wifi;
  /// Wi-Fi's WPA, with a network chosen in `wpa_supplicant.conf`; none
  /// otherwise.
  std::optional<CWPASupplicant> security;
  /// What was chosen; `Medium::None` at the start. `CurrentNetworkState()`
  /// names the connected state by it.
  Medium medium = Medium::None;
  /// How far it got; `NetworkState::Off` at the start.
  std::atomic<NetworkState> state{NetworkState::Off};
  /// The firmware folder with the card's volume (`card::Volume()`), as
  /// `"SD:/firmware/"` or `"USB:/firmware/"`; Circle keeps the pointer.
  std::array<char, card::kPathBytes> firmware_path{};
  /// The Wi-Fi settings with the card's volume, as
  /// `"SD:/wpa_supplicant.conf"`; Circle keeps the pointer likewise.
  std::array<char, card::kPathBytes> wpa_path{};
};

/// The one network.
Link s_Link;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one network, see above

/**
 * @brief Whether a file is on the card and not empty.
 * @param path Its path on the card.
 * @return `true` if it is a file of `1` byte or more; `false` for a folder,
 *         an empty file and none.
 */
bool CardFileFilled(std::string_view path) {
  card::Entry entry;
  return card::Stat(path, &entry) == card::Result::Ok && !entry.folder && entry.size > 0;
}

/**
 * @brief Whether the card holds the Wi-Fi chip's firmware.
 * @return `true` if every file of `kWifiFirmware` is in `kFirmwareFolder`
 *         and not empty, `false` if one is missing.
 */
bool HasWifiFirmware() {
  return std::all_of(kWifiFirmware.begin(), kWifiFirmware.end(), [](std::string_view name) {
    TextLine path;
    path << kFirmwareFolder << name;
    return CardFileFilled(path.View());
  });
}

/**
 * @brief Marks how far the network got, and logs a failure.
 * @param state The state.
 * @param failure What failed, logged as an error from `"network"`; empty,
 *        the default, logs nothing.
 */
void Reach(NetworkState state, std::string_view failure = {}) {
  s_Link.state.store(state, std::memory_order_release);
  if (!failure.empty()) {
    LogLine(kNetworkLogSource, LogError) << failure;
  }
}

/**
 * @brief Starts what runs on the network once its stack is up: the name
 *        service and the clock. The admin starts after the network, by
 *        `StartAdminServer()` in `boards/raspberry-pi/admin/admin_start.hpp`.
 * @param stack The network stack.
 */
void StartServices(CNetSubSystem &stack) {
  StartNameService(&stack);
  StartClock(&stack);
}

/**
 * @brief Starts Ethernet, and logs `"Ethernet started"`.
 * @param hostname The name the Pi asks DHCP for, from `ChooseHostname()`.
 * @return The network stack once it is up, waiting for DHCP, or `nullptr`
 *         if it didn't start, with the state `EthernetFailed`.
 */
CNetSubSystem *StartEthernet(const char *hostname) {
  Reach(NetworkState::EthernetStarting);
  CNetSubSystem &stack = s_Link.stack.emplace(nullptr, nullptr, nullptr, nullptr, hostname, NetDeviceTypeEthernet);
  if (!stack.Initialize(FALSE)) {
    s_Link.stack.reset();
    Reach(NetworkState::EthernetFailed, "Cannot start Ethernet");
    return nullptr;
  }
  Reach(NetworkState::EthernetWaiting);
  LogLine(kNetworkLogSource, LogNotice) << "Ethernet started";
  return &stack;
}

/**
 * @brief Starts Wi-Fi's chip and stack.
 * @param hostname The name the Pi asks DHCP for, from `ChooseHostname()`.
 * @return The network stack once it is up, or `nullptr` with the state
 *         `WifiFirmwareMissing` or `WifiFailed`.
 */
CNetSubSystem *StartWifi(const char *hostname) {
  if (!HasWifiFirmware() || card::VolumePath(kFirmwareFolder, s_Link.firmware_path) == 0) {
    Reach(NetworkState::WifiFirmwareMissing);
    LogLine(kNetworkLogSource, LogError) << "Wi-Fi firmware is missing from " << kFirmwareFolder;
    return nullptr;
  }
  Reach(NetworkState::WifiStarting);
  if (!s_Link.wifi.emplace(s_Link.firmware_path.data()).Initialize()) {
    s_Link.wifi.reset();
    Reach(NetworkState::WifiFailed, "Cannot start the Wi-Fi chip");
    return nullptr;
  }
  CNetSubSystem &stack = s_Link.stack.emplace(nullptr, nullptr, nullptr, nullptr, hostname, NetDeviceTypeWLAN);
  if (!stack.Initialize(FALSE)) {
    s_Link.stack.reset();
    s_Link.wifi.reset();
    Reach(NetworkState::WifiFailed, "Cannot start the Wi-Fi network stack");
    return nullptr;
  }
  return &stack;
}

/**
 * @brief Joins the Wi-Fi network the card's settings name, if they name
 *        one: the state becomes `WifiConnecting` and the log hears
 *        `"Wi-Fi started"`; without `wpa_supplicant.conf` it becomes
 *        `WifiNoNetwork`, with a warning, and with a WPA that doesn't start
 *        `WifiFailed`.
 */
void JoinWifi() {
  // Without a network to join, Wi-Fi still runs so the menu can scan for one.
  if (!CardFileFilled(kWpaConfig) || card::VolumePath(kWpaConfig, s_Link.wpa_path) == 0) {
    Reach(NetworkState::WifiNoNetwork);
    LogLine(kNetworkLogSource, LogWarning) << "No " << kWpaConfig << ": Wi-Fi started for scanning only";
    return;
  }
  if (!s_Link.security.emplace(s_Link.wpa_path.data()).Initialize()) {
    s_Link.security.reset();
    Reach(NetworkState::WifiFailed, "Cannot start Wi-Fi's WPA");
    return;
  }
  Reach(NetworkState::WifiConnecting);
  LogLine(kNetworkLogSource, LogNotice) << "Wi-Fi started";
}

/**
 * @brief Takes what the chip heard so far into the list.
 * @param wifi The Wi-Fi chip.
 * @param found The list, any size; empty takes nothing and only drops what
 *        the chip heard.
 * @param count How many of it hold a network, from `0` to its size.
 * @return How many hold one now, from @p count to the size of @p found.
 */
std::size_t TakeScanResults(CBcm4343Device &wifi, std::span<AccessPoint> found, std::size_t count) {
  std::array<std::uint8_t, FRAME_BUFFER_SIZE> message{};
  unsigned length = 0;
  while (wifi.ReceiveScanResult(message.data(), &length)) {
    count = AddScanResult(std::span<const std::uint8_t>{message}.first(std::min<std::size_t>(length, message.size())),
                          found, count);
  }
  return count;
}

}  // namespace

void StartNetwork(const CardSettings &settings) {
  // Chosen whether or not a network is: the emulator's gethostname() gives
  // it as well (prvsly_network_name()), with the network off too.
  const char *hostname = ChooseHostname(settings.Text(PRVSLY_SETTING_HOSTNAME, nullptr));
  const std::string_view chosen = settings.Text(PRVSLY_SETTING_NETWORK, PRVSLY_SETTING_NETWORK_DEFAULT);
  if (chosen == PRVSLY_NETWORK_ETHERNET) {
    s_Link.medium = Medium::Ethernet;
  } else if (chosen == PRVSLY_NETWORK_WIFI) {
    s_Link.medium = Medium::Wifi;
  } else {
    Reach(NetworkState::Off);
    LogLine(kNetworkLogSource, LogNotice) << "No network chosen";
    return;
  }
  if (!SetTimeZone(ReadTimeZone(settings.Text(PRVSLY_SETTING_TIMEZONE, PRVSLY_SETTING_TIMEZONE_DEFAULT)))) {
    LogLine(kNetworkLogSource, LogWarning) << "Cannot set the time zone";
  }
  // Circle reads it when a connection is made, so it is set before the stack exists.
  CTCPConnection::SetReceiveWindow(kTcpReceiveWindowSegments);
  // The Pi 4, 400, 5, 500 and 500+ all have Ethernet and Wi-Fi on board.
  if (s_Link.medium == Medium::Ethernet) {
    if (CNetSubSystem *stack = StartEthernet(hostname)) {
      StartServices(*stack);
    }
    return;
  }
  if (CNetSubSystem *stack = StartWifi(hostname)) {
    StartServices(*stack);
    JoinWifi();
  }
}

NetworkState CurrentNetworkState() {
  std::array<char, kAddressBytes> address{};
  if (NetworkAddress(address)) {
    return s_Link.medium == Medium::Ethernet ? NetworkState::EthernetConnected : NetworkState::WifiConnected;
  }
  return s_Link.state.load(std::memory_order_acquire);
}

std::string_view NetworkStateText(NetworkState state) {
  switch (state) {
  case NetworkState::Off:
    return "Off";
  case NetworkState::EthernetStarting:
    return "Ethernet starting";
  case NetworkState::EthernetWaiting:
    return "Ethernet: waiting for address";
  case NetworkState::EthernetConnected:
    return "Ethernet connected";
  case NetworkState::EthernetFailed:
    return "Ethernet failed";
  case NetworkState::WifiNoNetwork:
    return "Wi-Fi: no network chosen";
  case NetworkState::WifiStarting:
    return "Wi-Fi starting";
  case NetworkState::WifiFailed:
    return "Wi-Fi failed";
  case NetworkState::WifiConnecting:
    return "Wi-Fi connecting";
  case NetworkState::WifiConnected:
    return "Wi-Fi connected";
  case NetworkState::WifiFirmwareMissing:
    return "Wi-Fi: firmware missing";
  }
  return "Unknown";
}

bool NetworkAddress(std::span<char> out) {
  return EvaluateOnCore0<bool>([&] {
    if (out.empty() || !s_Link.stack || !s_Link.stack->IsRunning()) {
      return false;
    }
    CString formatted;
    s_Link.stack->GetConfig()->GetIPAddress()->Format(&formatted);
    const std::string_view address{static_cast<const char *>(formatted)};
    if (address == kNoAddress || address.size() >= out.size()) {
      return false;
    }
    std::copy(address.begin(), address.end(), out.begin());
    At(out, address.size()) = '\0';
    return true;
  });
}

CNetSubSystem *NetworkStack() { return s_Link.stack ? &*s_Link.stack : nullptr; }

int ScanWifi(std::span<AccessPoint> found, void (*wait_ms)(unsigned)) {
  return EvaluateOnCore0<int>([&] {
    if (!s_Link.wifi) {
      return -1;
    }
    CBcm4343Device &wifi = s_Link.wifi.value();
    // What the chip heard before is no answer to this scan.
    static_cast<void>(TakeScanResults(wifi, {}, 0));
    if (!wifi.Control(kScanStart)) {  // NOLINT(cppcoreguidelines-pro-type-vararg): Circle's Control() takes a printf format, and the command has no arguments
      LogLine(kNetworkLogSource, LogError) << "Cannot start a Wi-Fi scan";
      return 0;
    }
    std::size_t count = 0;
    for (unsigned waited = 0; waited < kScanMs; waited += kScanStepMs) {
      count = TakeScanResults(wifi, found, count);
      wait_ms(kScanStepMs);
    }
    static_cast<void>(wifi.Control(kScanStop));  // NOLINT(cppcoreguidelines-pro-type-vararg): as kScanStart's
    count = TakeScanResults(wifi, found, count);
    LogLine(kNetworkLogSource, LogNotice) << "Wi-Fi scan found " << count << " networks";
    return static_cast<int>(count);
  });
}

}  // namespace prvsly
