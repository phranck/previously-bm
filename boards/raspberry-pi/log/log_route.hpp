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

#include "boards/raspberry-pi/log/log_destination.hpp"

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
 * @param destination `LogDestination::Uart` sends text to the serial port
 *        only, `LogDestination::File` to the log file only, and
 *        `LogDestination::Off` nowhere.
 * @return The route; both `false` for nowhere.
 */
[[nodiscard]] constexpr LogRoute RouteFor(LogDestination destination) {
  switch (destination) {
  case LogDestination::Uart:
    return LogRoute{.serial = true, .file = false};
  case LogDestination::File:
    return LogRoute{.serial = false, .file = true};
  case LogDestination::Off:
    break;
  }
  return LogRoute{};
}

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_LOG_LOG_ROUTE_HPP_
