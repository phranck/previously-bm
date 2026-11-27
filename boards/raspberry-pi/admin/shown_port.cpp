/**
 * @file shown_port.cpp
 * @brief The port the admin listens on, as the Pi shows it: see `shown_port.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/shown_port.hpp"

#include <atomic>
#include <cstdint>

namespace prvsly {

namespace {

static_assert(std::atomic<std::uint16_t>::is_always_lock_free, "the emulator's core reads the port without a lock");

/// The one port shown; `kNoAdminPort` at the start. The port is the whole publication and orders no other memory, so it is stored and loaded relaxed.
std::atomic<std::uint16_t> s_nShownPort{kNoAdminPort};  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one port the Pi shows, see the header

}  // namespace

void PublishAdminPort(std::uint16_t port) { s_nShownPort.store(port, std::memory_order_relaxed); }

std::uint16_t PublishedAdminPort() { return s_nShownPort.load(std::memory_order_relaxed); }

}  // namespace prvsly
