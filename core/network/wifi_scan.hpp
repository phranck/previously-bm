/**
 * @file wifi_scan.hpp
 * @brief The Wi-Fi networks in the chip's scan results.
 *
 * The Pi's Wi-Fi chip (Broadcom's, through Circle's `CBcm4343Device`)
 * reports the access points it hears in `"escan"` result messages, each a
 * header and a list of BSS records, which this reads from their bytes. The
 * Pi's scan takes every message the chip gives for 4 s (`ScanWifi` in
 * `boards/raspberry-pi/network/link.cpp`), and the menu lists what it found
 * (`prvsly_wifi_scan` in `host/networking.h`). Pure computation, so
 * `core/network/wifi_scan_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NETWORK_WIFI_SCAN_HPP_
#define PRVSLY_CORE_NETWORK_WIFI_SCAN_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly {

/// The most bytes a Wi-Fi network's name has: `32`. A longer name in a
/// record is cut to it. The emulator's list has room for as many and a NUL
/// (`PRVSLY_WIFI_SSID_BYTES` in `host/networking.h`).
inline constexpr std::size_t kSsidBytesMax = 32;

/** @brief A Wi-Fi network the scan heard. */
struct AccessPoint {
  /// Its name, `1` to `kSsidBytesMax` bytes, and a NUL; all `0`, no name,
  /// by default. The menu lists networks by it.
  std::array<char, kSsidBytesMax + 1> ssid{};
  /// Its name's bytes before the terminating NUL, including any embedded NUL;
  /// `0`, the default, for no name.
  std::size_t ssid_length = 0;
  /// Its strongest signal heard, in dBm, from `-32768` to `32767` as the
  /// chip reports it; `0` by default. The menu lists the strongest first and
  /// shows the figure.
  int signal = 0;
  /// `true` if it needs a password, `false`, the default, if it is open. The
  /// menu marks a secure network with `"* "` before its signal, and the F12
  /// menu calls it secure (`NetworkNote()` in
  /// `interface/f12/menu_settings.hpp`).
  bool secure = false;
};

/**
 * @brief Adds the networks of one scan result message to a list.
 *
 * A network already in the list keeps its place and its strongest signal;
 * a new one is added while the list has room. A message too short for its
 * header and one whole record, a record whose length runs past the message,
 * and a record too short for its signal end the reading. A record without a
 * name is left out.
 *
 * @param message The message's bytes, little-endian as the chip sends them,
 *        any number of them.
 * @param found The list, any size; the Pi's has room for `32` networks
 *        (`kScanNetworksMax` in `boards/raspberry-pi/kernel/host_entry.cpp`),
 *        or fewer if the menu asks for fewer.
 * @param count How many of @p found hold a network, from `0` to its size.
 * @return How many hold one now, from @p count to the size of @p found.
 */
std::size_t AddScanResult(std::span<const std::uint8_t> message, std::span<AccessPoint> found, std::size_t count);

}  // namespace prvsly

#endif  // PRVSLY_CORE_NETWORK_WIFI_SCAN_HPP_
