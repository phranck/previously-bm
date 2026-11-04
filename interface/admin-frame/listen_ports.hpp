/**
 * @file listen_ports.hpp
 * @brief The port the admin listens on: the first of a list that can be listened on.
 *
 * The Pi's admin takes HTTP's own port and falls back to a second one when it
 * cannot listen on the first (`kAdminPorts` in
 * `boards/raspberry-pi/admin/admin_start.hpp`). The choice knows nothing of
 * sockets, so `listen_ports_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_LISTEN_PORTS_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_LISTEN_PORTS_HPP_

#include <cstdint>
#include <optional>
#include <span>

namespace prvsly::admin {

/**
 * @brief Listens on the first port of a list that takes it.
 *
 * The ports are tried in their order, and none after the first that works.
 *
 * @tparam ListenOn A call `bool(std::uint16_t port)` that listens on the port and says whether it could, such as `PiAdmin::Listen()`.
 * @param ports The ports, the preferred one first; may be empty.
 * @param listen_on The call, asked once for each port tried.
 * @return The port listened on; `std::nullopt` if no port took it, and for an empty list.
 */
template <typename ListenOn>
[[nodiscard]] std::optional<std::uint16_t> ListenOnFirst(std::span<const std::uint16_t> ports, ListenOn listen_on) {
  for (const std::uint16_t port : ports) {
    if (listen_on(port)) {
      return port;
    }
  }
  return std::nullopt;
}

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_LISTEN_PORTS_HPP_
