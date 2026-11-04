/**
 * @file link.hpp
 * @brief The Pi's way onto the network: Ethernet or Wi-Fi, as the settings
 *        choose, and what it has reached.
 *
 * `StartNetwork()` runs once on core 0 at start, before USB, and starts the
 * name service and the clock once the network stack is up.
 * Afterwards core 1 reads the state and the address, for the menu
 * (`prvsly_network_status()` and `prvsly_network_address()` in
 * `boards/raspberry-pi/kernel/host_entry.cpp`) and for the admin, which
 * runs as Circle's tasks there, and the Wi-Fi scan runs on core 1 for the
 * menu.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_NETWORK_LINK_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_NETWORK_LINK_HPP_

#include "core/network/wifi_scan.hpp"

#include <cstddef>
#include <span>
#include <string_view>

class CNetSubSystem;

namespace prvsly {

class CardSettings;

/// Room for an address as text and its NUL: `16` bytes, as
/// `"255.255.255.255"` takes. `prvsly_network_status()` and the admin read
/// the address into this much; `NetworkAddress()` gives nothing to less.
inline constexpr std::size_t kAddressBytes = 16;

/**
 * @brief How far the network got.
 *
 * `StartNetwork()` sets each state but the two connected ones as it goes;
 * `CurrentNetworkState()` gives a connected one once the stack has its
 * address. Each has its text for people (`NetworkStateText()`), which the
 * menu shows until there is an address.
 */
enum class NetworkState {
  /// No network chosen: `network` is `off` or anything unknown. `"Off"`.
  /// The start, too.
  Off,
  /// Ethernet is starting. `"Ethernet starting"`.
  EthernetStarting,
  /// Ethernet waits for DHCP's address. `"Ethernet: waiting for address"`.
  EthernetWaiting,
  /// Ethernet has its address. `"Ethernet connected"`; the menu shows
  /// `"Ethernet "` and the address instead.
  EthernetConnected,
  /// Ethernet didn't start, which the log hears as `"Cannot start
  /// Ethernet"`. `"Ethernet failed"`.
  EthernetFailed,
  /// Wi-Fi runs, for scanning, without a network chosen: the card has no
  /// `wpa_supplicant.conf`, or an empty one. `"Wi-Fi: no network chosen"`.
  WifiNoNetwork,
  /// Wi-Fi is starting. `"Wi-Fi starting"`.
  WifiStarting,
  /// Wi-Fi didn't start: its chip, its network stack or its WPA, which the
  /// log names. `"Wi-Fi failed"`.
  WifiFailed,
  /// Wi-Fi joins its network. `"Wi-Fi connecting"`.
  WifiConnecting,
  /// Wi-Fi has its address. `"Wi-Fi connected"`; the menu shows `"Wi-Fi "`
  /// and the address instead.
  WifiConnected,
  /// The card lacks the Wi-Fi chip's firmware in `/firmware/`, and Wi-Fi
  /// doesn't start. `"Wi-Fi: firmware missing"`.
  WifiFirmwareMissing,
};

/**
 * @brief Brings the network up as the settings choose, and starts what
 *        runs on it: the name service and the clock.
 *
 * The kernel calls it once, after the console and before USB
 * (`Kernel::Start` in `boards/raspberry-pi/kernel/pi_kernel.cpp`). With
 * `network` off it chooses the hostname, logs `"No network chosen"` and
 * stops there: no time zone, no clock and no name service. The admin starts
 * after it, by `StartAdminServer()`, and needs the stack this starts.
 *
 * @param settings The settings: `network` chooses Ethernet, Wi-Fi or none;
 *        `hostname` the name asked of DHCP and answered to; `timezone` the
 *        zone set (`core/settings/settings.h` lists their values and defaults).
 */
void StartNetwork(const CardSettings &settings);

/**
 * @brief How far the network got.
 * @return `EthernetConnected` or `WifiConnected` once the stack has an
 *         address, else the state `StartNetwork()` reached.
 */
[[nodiscard]] NetworkState CurrentNetworkState();

/**
 * @brief A state for people, as the menu shows it.
 * @param state The state, any.
 * @return Its text, as `NetworkState` lists it; `"Unknown"` for a value
 *         outside the list.
 */
[[nodiscard]] std::string_view NetworkStateText(NetworkState state);

/**
 * @brief The Pi's address, once DHCP gave it one.
 * @param out Where the address goes as dotted text, with its NUL; `16`
 *        bytes (`kAddressBytes`) hold any.
 * @return `true` with the address; `false`, with @p out untouched, before
 *         the Pi has an address, without a network, and when @p out is too
 *         small for it.
 */
bool NetworkAddress(std::span<char> out);

/**
 * @brief The network stack, for the sockets and the services on it.
 * @return It, or `nullptr` without a network, as with `network` off or a
 *         start that failed.
 */
[[nodiscard]] CNetSubSystem *NetworkStack();

/**
 * @brief Scans for Wi-Fi networks for 4 s (`kScanMs` in `link.cpp`); core 1,
 *        for the menu (`prvsly_wifi_scan()`).
 *
 * What the chip heard before is dropped first. The chip scans again every
 * 3 s meanwhile, and the result, the count, is logged as `"Wi-Fi scan found
 * "` and `" networks"`.
 *
 * @param found Where the networks go, any size: a network already found
 *        keeps its strongest signal, and one heard once the list is full is
 *        left out (`AddScanResult()`).
 * @param wait_us Waits this many microseconds between two looks at what
 *        the chip heard, letting Circle's tasks run and core 1 show it is
 *        alive; it gets `100000`, 100 ms, each time. `prvsly_wifi_scan()`
 *        passes `prvsly_sleep_us()`.
 * @return How many were found, from `0` to the size of @p found; `0` also
 *         when the chip doesn't start a scan, which the log hears. `-1` if
 *         Wi-Fi isn't running: it runs only when it is the network chosen,
 *         its firmware is on the card, and its chip and stack started.
 */
int ScanWifi(std::span<AccessPoint> found, void (*wait_us)(unsigned));

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_NETWORK_LINK_HPP_
