/**
 * @file shown_port.cpp
 * @brief The port the admin listens on, as the Pi shows it: see `shown_port.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/shown_port.hpp"

#include <cstdint>

namespace prvsly {

namespace {

/// The one port shown; `kNoAdminPort` at the start.
std::uint16_t s_nShownPort = kNoAdminPort;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one port the Pi shows, see the header

}  // namespace

void PublishAdminPort(std::uint16_t port) { s_nShownPort = port; }

std::uint16_t PublishedAdminPort() { return s_nShownPort; }

}  // namespace prvsly
