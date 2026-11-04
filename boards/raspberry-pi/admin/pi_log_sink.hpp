/**
 * @file pi_log_sink.hpp
 * @brief The lines of the admin's connections, in Circle's log.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_PI_LOG_SINK_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_PI_LOG_SINK_HPP_

#include "interface/admin-frame/connection.hpp"

#include <string_view>

namespace prvsly {

/** @brief Writes each line the admin's connections log to Circle's log, as a notice under `kAdminLogSource`. */
class PiLogSink final : public admin::LogSink {
public:
  /**
   * @brief Writes one line.
   * @param line The text without its line end; a line longer than `TextLine::kLengthMax`, `255` characters, is cut.
   */
  void Write(std::string_view line) override;
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_PI_LOG_SINK_HPP_
