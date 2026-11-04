/**
 * @file pi_log_sink.cpp
 * @brief The admin's connection lines in Circle's log: see `pi_log_sink.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/pi_log_sink.hpp"

#include "boards/raspberry-pi/admin/log_source.hpp"
#include "boards/raspberry-pi/log/log.hpp"

namespace prvsly {

void PiLogSink::Write(std::string_view line) { LogLine(kAdminLogSource, LogNotice) << line; }

}  // namespace prvsly
