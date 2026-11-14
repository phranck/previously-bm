/**
 * @file paths.hpp
 * @brief The log file paths on the Pi's card, shared by the log and admin stores.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_LOG_PATHS_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_LOG_PATHS_HPP_

namespace prvsly {

/// The log file on the SD card: `"/previously.log"`, in the card's root.
inline constexpr const char *kLogFilePath = "/previously.log";

/// The log file's older file: `"/previously.log.old"`, beside it.
inline constexpr const char *kOlderLogFilePath = "/previously.log.old";

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_LOG_PATHS_HPP_
