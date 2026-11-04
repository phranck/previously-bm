/**
 * @file log_source.hpp
 * @brief How the network writes to the log.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_NETWORK_LOG_SOURCE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_NETWORK_LOG_SOURCE_HPP_

namespace prvsly {

/// The name the network's lines carry in the log: `"network"`, which
/// Circle's logger writes before the line and `": "`. Its start
/// (`link.cpp`), its name (`name.cpp`), its clock (`clock.cpp`) and its
/// mDNS responder (`responder.cpp`) log under it.
inline constexpr const char *kNetworkLogSource = "network";

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_NETWORK_LOG_SOURCE_HPP_
