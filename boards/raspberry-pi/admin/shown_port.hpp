/**
 * @file shown_port.hpp
 * @brief The port the admin listens on, as the Pi shows it: the admin's task puts it here, the emulator's front end reads it.
 *
 * The front end shows the web address once the admin listens on port 8810.
 * The task runs on the admin's core and
 * the front end on the emulator's, so the port is an atomic that each side
 * reads and writes whole.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_SHOWN_PORT_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_SHOWN_PORT_HPP_

#include <cstdint>

namespace prvsly {

/// The port shown before the admin listens, and without an admin: `0`, which no admin listens on.
inline constexpr std::uint16_t kNoAdminPort = 0;

/**
 * @brief Puts the port the admin listens on.
 * @param port The port, `kAdminPort` in `core/network/web_address.hpp`; `kNoAdminPort` takes it away.
 */
void PublishAdminPort(std::uint16_t port);

/**
 * @brief The port the admin listens on.
 * @return The port the task put; `kNoAdminPort` before the admin listens and without an admin.
 */
[[nodiscard]] std::uint16_t PublishedAdminPort();

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_SHOWN_PORT_HPP_
