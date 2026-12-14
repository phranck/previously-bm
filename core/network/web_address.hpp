/**
 * @file web_address.hpp
 * @brief The web UI's address as the screen shows it: the scheme, the host, the port where it isn't HTTP's own, and `/`.
 *
 * The Pi serves the admin only on port 8810.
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

/// The only Web Admin port, also used by the desktop simulator for its notification.
inline constexpr std::uint16_t kAdminPort = 8810;

/**
 * @brief The address that opens the web UI from a browser.
 * @param host The machine's address or name, as `"10.0.0.159"`, any text.
 * @param port The port the admin listens on: `kHttpPort` is left out of the address, and any other port is named after a `:`.
 * @param out Where the address goes; `48` bytes hold every IPv4 address with any port.
 * @return `kHttpScheme`, @p host, `:` and @p port where it is not `kHttpPort`, and `/`, as `"http://10.0.0.159/"` or `"http://10.0.0.159:8810/"`: a prefix of @p out without a NUL. Empty where it does not fit @p out.
 */
[[nodiscard]] std::string_view WebAddress(std::string_view host, std::uint16_t port, std::span<char> out);

}  // namespace prvsly

#endif  // PRVSLY_CORE_NETWORK_WEB_ADDRESS_HPP_
