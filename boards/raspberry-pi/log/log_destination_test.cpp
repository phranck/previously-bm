//
// log_destination_test.cpp
//
// Tests of boards/raspberry-pi/log/log_destination.hpp: each alternative
// keeps the value host/log.h gives it, and only the exact words "uart" and
// "file" of enable_logging choose the serial port and the file.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "boards/raspberry-pi/log/log_destination.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <string_view>

namespace {

using prvsly::LogDestination;
using prvsly::LogDestinationFor;
using prvsly::test::Check;

/// The test's name in each line it prints.
constexpr const char *kName = "log_destination";

/// Settings no destination is named by, which must each turn the log off:
/// empty, other letter cases, padded, cut short, longer, and a number that
/// was once a destination's value.
constexpr std::array<std::string_view, 8> kUnknownSettings = {
    "", "UART", "File", " uart", "uart ", "fil", "files", "1",
};

}  // namespace

int main() {
  Check(static_cast<int>(LogDestination::Off) == PRVSLY_LOG_OFF, kName, "Off keeps PRVSLY_LOG_OFF");
  Check(static_cast<int>(LogDestination::Uart) == PRVSLY_LOG_UART, kName, "Uart keeps PRVSLY_LOG_UART");
  Check(static_cast<int>(LogDestination::File) == PRVSLY_LOG_FILE, kName, "File keeps PRVSLY_LOG_FILE");

  Check(LogDestinationFor(PRVSLY_LOGGING_UART) == LogDestination::Uart, kName, "uart chooses the serial port");
  Check(LogDestinationFor(PRVSLY_LOGGING_FILE) == LogDestination::File, kName, "file chooses the log file");
  Check(LogDestinationFor(PRVSLY_LOGGING_OFF) == LogDestination::Off, kName, "off turns the log off");
  Check(LogDestinationFor(PRVSLY_SETTING_LOGGING_DEFAULT) == LogDestination::Off, kName,
        "a missing setting turns the log off");
  for (const std::string_view setting : kUnknownSettings) {
    Check(LogDestinationFor(setting) == LogDestination::Off, kName, "an unknown setting turns the log off");
  }
  return prvsly::test::Finish();
}
