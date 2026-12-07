/**
 * @file log_route.hpp
 * @brief Which way out a log destination sends text: the serial port or the
 *        log file, never both.
 *
 * The user chooses one by `enable_logging` (`docs/guide.md`, Logging). The
 * serial port sends about 11 bytes a millisecond, and a line that finds its
 * transmit buffer full waits on the core that writes it
 * (`serial_text::SendWhole()`), so a log that goes to the file keeps away
 * from it (#623).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_LOG_LOG_ROUTE_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_LOG_LOG_ROUTE_HPP_

#include "host/log.h"

namespace prvsly {

/** @brief Where text written to the log device goes. */
struct LogRoute {
  /// Whether it goes to the serial port; `false` by default.
  bool serial = false;
  /// Whether it is queued for the log file; `false` by default.
  bool file = false;
};

/**
 * @brief The way out for a destination.
 * @param destination `PRVSLY_LOG_UART` sends text to the serial port only,
 *        `PRVSLY_LOG_FILE` to the log file only; `PRVSLY_LOG_OFF` and any
 *        other value send it nowhere.
 * @return The route; both `false` for nowhere.
 */
[[nodiscard]] constexpr LogRoute RouteFor(int destination) {
  return LogRoute{.serial = destination == PRVSLY_LOG_UART, .file = destination == PRVSLY_LOG_FILE};
}

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_LOG_LOG_ROUTE_HPP_
