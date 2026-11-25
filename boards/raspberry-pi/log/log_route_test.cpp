//
// log_route_test.cpp
//
// Tests of boards/raspberry-pi/log/log_route.hpp: each destination sends
// the log one way, the file never also to the serial port.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "boards/raspberry-pi/log/log_route.hpp"
#include "core/testing/check.hpp"

namespace {

using prvsly::test::Check;

constexpr const char *kName = "log_route";

/// A destination the log device does not know.
constexpr int kUnknownDestination = 7;

}  // namespace

int main() {
  const prvsly::LogRoute uart = prvsly::RouteFor(PRVSLY_LOG_UART);
  Check(uart.serial && !uart.file, kName, "uart goes to the serial port only");
  const prvsly::LogRoute file = prvsly::RouteFor(PRVSLY_LOG_FILE);
  Check(file.file && !file.serial, kName, "file goes to the log file only, not the serial port");
  const prvsly::LogRoute off = prvsly::RouteFor(PRVSLY_LOG_OFF);
  Check(!off.serial && !off.file, kName, "off goes nowhere");
  const prvsly::LogRoute unknown = prvsly::RouteFor(kUnknownDestination);
  Check(!unknown.serial && !unknown.file, kName, "an unknown destination goes nowhere");
  return prvsly::test::Finish();
}
