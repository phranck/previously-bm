/**
 * @file log_source.hpp
 * @brief How the HTTP admin writes to the log.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_LOG_SOURCE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_LOG_SOURCE_HPP_

namespace prvsly {

/// The name the HTTP admin's lines carry in the log: `"admin"`, which Circle's
/// logger writes before the line and `": "`. Its start (`admin_start.cpp`),
/// its task (`admin_task.cpp`), its machine (`pi_admin.cpp`) and the lines of
/// its connections (`pi_log_sink.cpp`) log under it.
inline constexpr const char *kAdminLogSource = "admin";

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_LOG_SOURCE_HPP_
