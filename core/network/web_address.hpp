/**
 * @file web_address.hpp
 * @brief The web UI's address as the screen shows it: the scheme, the host, the port where it isn't HTTP's own, and `/`.
 *
 * The Pi's admin listens on `kAdminPort`, and on `kAdminFallbackPort` where it
 * cannot have that (`kAdminPorts` in `boards/raspberry-pi/admin/admin_start.hpp`).
 * The front end shows the address in the web UI's notification
 * (`ShowNetworkAddress` in `emulator/previous/machine/front_end.cpp`), so it
 * names the port the admin listens on whenever a browser would not take it by
 * itself. Pure, so `web_address_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NETWORK_WEB_ADDRESS_HPP_
#define PRVSLY_CORE_NETWORK_WEB_ADDRESS_HPP_

#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly {

/// The scheme of the admin's pages: `"http://"`, as the admin serves no TLS.
inline constexpr std::string_view kHttpScheme = "http://";

/// HTTP's own port: `80`, which a browser takes for an address that names none, so an address on it leaves the port out.
inline constexpr std::uint16_t kHttpPort = 80;

/// The port the admin listens on: `8810`, the port the admin of Previously's Linux variant listens on as well, so one address opens the web UI whichever variant a Pi runs. The screen's address names it (`WebAddress()`), as it is not `kHttpPort`. The Pi's admin tries it first (`kAdminPorts` in `boards/raspberry-pi/admin/admin_start.hpp`), and the desktop simulator answers it (`prvsly_admin_port()` in `boards/desktop/simulator/host_entry.cpp`).
inline constexpr std::uint16_t kAdminPort = 8810;

/// The port the admin listens on when `kAdminPort` cannot be listened on: `8080`. The screen's address then names it. Circle's TCP `Bind()` does not refuse a port another socket holds (`CSocket::Bind` in Circle's `lib/net/socket.cpp`), so on the Pi as it stands the admin gets `kAdminPort`.
inline constexpr std::uint16_t kAdminFallbackPort = 8080;

/**
 * @brief The address that opens the web UI from a browser.
 * @param host The machine's address or name, as `"10.0.0.159"`, any text.
 * @param port The port the admin listens on: `kHttpPort` is left out of the address, and any other port is named after a `:`.
 * @param out Where the address goes; `48` bytes hold every IPv4 address with any port.
 * @return `kHttpScheme`, @p host, `:` and @p port where it is not `kHttpPort`, and `/`, as `"http://10.0.0.159/"` or `"http://10.0.0.159:8080/"`: a prefix of @p out without a NUL. Empty where it does not fit @p out.
 */
[[nodiscard]] std::string_view WebAddress(std::string_view host, std::uint16_t port, std::span<char> out);

}  // namespace prvsly

#endif  // PRVSLY_CORE_NETWORK_WEB_ADDRESS_HPP_
