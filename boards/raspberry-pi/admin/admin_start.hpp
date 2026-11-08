/**
 * @file admin_start.hpp
 * @brief Starts the HTTP admin if `admin` or `utcp` is enabled and the start counter allows it.
 *
 * The kernel calls `StartAdminServer()` once on core 0 as it starts, after
 * `StartNetwork()` (`Kernel::Start` in `boards/raspberry-pi/kernel/pi_kernel.cpp`).
 * The admin runs as a Circle task and is the Pi's only web server. Its start is
 * counted on the card before it begins (`PRVSLY_ADMIN_STARTS_FILE`), the count
 * goes back to none once the admin has run `admin::kProofSeconds` after
 * answering a request, and a count at `admin::kStartsLimit` keeps the admin off
 * (`interface/admin-frame/start_guard.hpp`). A boot whose admin is left off that
 * way runs `AdminOffTask`, which clears the count once the Pi has run
 * `admin::kProofSeconds`, so the next boot starts the admin again.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_ADMIN_START_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_ADMIN_START_HPP_

#include "boards/raspberry-pi/circle/pi_cores.hpp"
#include "core/network/web_address.hpp"

#include <array>
#include <cstdint>

class Pi4Sound;

namespace prvsly {

class CardSettings;

/// The port the admin listens on: `kHttpPort`, `80`, HTTP's own, so a browser reaches it at the Pi's bare address.
inline constexpr std::uint16_t kAdminPort = kHttpPort;

/// The port the admin listens on when `kAdminPort` cannot be listened on: `8080`. The screen's address then names it (`WebAddress()` in `core/network/web_address.hpp`, through `prvsly_admin_port()`). Circle's TCP `Bind()` does not refuse a port another socket holds (`CSocket::Bind` in Circle's `lib/net/socket.cpp`), so on the Pi as it stands the admin gets `kAdminPort`.
inline constexpr std::uint16_t kAdminFallbackPort = 8080;

/// The ports the admin tries, in this order (`admin::ListenOnFirst()` in `interface/admin-frame/listen_ports.hpp`): `kAdminPort`, then `kAdminFallbackPort`.
inline constexpr std::array<std::uint16_t, 2> kAdminPorts = {kAdminPort, kAdminFallbackPort};

/**
 * @brief Starts the admin as a task, if it is to run.
 *
 * First it logs the `os_prefix` `config.txt` names and the kernel the firmware
 * started by it (`LogKernelPlace()`), whether or not the admin runs. It starts nothing and logs nothing when both `admin`
 * and `utcp` are off, since the owner turned both off. It starts nothing and logs why when there is no network,
 * when the count is at the limit, and when the count cannot be written. Otherwise it
 * writes the count plus one to the card and starts the task, which waits for the
 * network's address, listens on the first of `kAdminPorts` it can and logs
 * `"HTTP admin listening on port "` and that port.
 *
 * @param settings The settings: `admin` (`PRVSLY_SETTING_ADMIN`) and `utcp`
 *        (`PRVSLY_SETTING_UTCP`), either of which starts the server.
 * @param meters What the cores keep of the time they wait, which the admin shows as their load; it outlives the admin.
 * @param sound The Pi's sound, whose output playing the admin's status tells (`Pi4Sound::State()`); it outlives the admin.
 */
void StartAdminServer(CardSettings &settings, const PiCoreMeters &meters, Pi4Sound &sound);

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_ADMIN_START_HPP_
