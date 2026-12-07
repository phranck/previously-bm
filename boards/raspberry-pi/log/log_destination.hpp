/**
 * @file log_destination.hpp
 * @brief Where the Pi's log goes, as one of three alternatives, and how the
 *        `enable_logging` setting chooses it.
 *
 * The log device holds one (`LogDevice` in `log_device.hpp`), and the kernel
 * sets it as it starts (`Kernel::StartConsole` in
 * `boards/raspberry-pi/kernel/pi_kernel.cpp`). The alternatives take the
 * values of `host/log.h`'s `PRVSLY_LOG_OFF`, `PRVSLY_LOG_UART` and
 * `PRVSLY_LOG_FILE`, so those stay the one definition of the numbers.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_LOG_LOG_DESTINATION_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_LOG_LOG_DESTINATION_HPP_

#include "core/settings/settings.h"
#include "host/log.h"

#include <cstdint>
#include <string_view>

namespace prvsly {

/**
 * @brief Where the log goes: nowhere, the serial port, or the log file.
 *
 * The log device starts at `Uart` (`LogDevice::GetDestination()`), and the
 * kernel changes it once, as it starts, by `enable_logging`
 * (`LogDestinationFor()`). Its underlying type is one byte, so the log
 * device's atomic copy is lock free on every core and in interrupts.
 */
enum class LogDestination : std::uint8_t {
  /// Nowhere, `PRVSLY_LOG_OFF`: the log device drops every line. The kernel
  /// chooses it for any `enable_logging` but `"uart"` and `"file"`, the
  /// default `"off"` among them, and the log device falls back to it when
  /// the log file cannot be opened or written.
  Off = PRVSLY_LOG_OFF,
  /// The serial port, GPIO14 and GPIO15 at 115200 baud, `PRVSLY_LOG_UART`:
  /// where the log goes as the Pi starts, and with `enable_logging=uart`
  /// after that.
  Uart = PRVSLY_LOG_UART,
  /// The file `/previously.log` on the card, and not the serial port,
  /// `PRVSLY_LOG_FILE`: with `enable_logging=file`. The file then starts with
  /// what Circle's logger has held since the Pi started
  /// (`Kernel::SetLogDestination`).
  File = PRVSLY_LOG_FILE,
};

/**
 * @brief The destination an `enable_logging` value chooses.
 *
 * The value comes from the card's settings or `cmdline.txt`, so it may be
 * anything. Only the exact words `PRVSLY_LOGGING_UART` and
 * `PRVSLY_LOGGING_FILE` choose the serial port and the file; every other
 * value, an empty one and one in other letter cases included, turns the log
 * off, as `PRVSLY_LOGGING_OFF` documents.
 *
 * @param setting The setting's value, any text; `PRVSLY_SETTING_LOGGING_DEFAULT`
 *        where the setting is missing.
 * @return `LogDestination::Uart` for `"uart"`, `LogDestination::File` for
 *         `"file"`, and `LogDestination::Off` for anything else.
 */
[[nodiscard]] constexpr LogDestination LogDestinationFor(std::string_view setting) {
  if (setting == PRVSLY_LOGGING_UART) {
    return LogDestination::Uart;
  }
  if (setting == PRVSLY_LOGGING_FILE) {
    return LogDestination::File;
  }
  return LogDestination::Off;
}

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_LOG_LOG_DESTINATION_HPP_
