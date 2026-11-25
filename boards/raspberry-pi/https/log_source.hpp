/**
 * @file log_source.hpp
 * @brief How the HTTPS client writes to the log.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_HTTPS_LOG_SOURCE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_HTTPS_LOG_SOURCE_HPP_

namespace prvsly {

/// The name the HTTPS client's lines carry in the log: `"https"`, which
/// Circle's logger writes before the line and `": "`. The transport
/// (`pi_transport.cpp`) logs under it why a connection or its certificate
/// failed.
inline constexpr const char *kHttpsLogSource = "https";

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_HTTPS_LOG_SOURCE_HPP_
