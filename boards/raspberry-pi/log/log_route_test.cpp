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

using prvsly::LogDestination;
using prvsly::test::Check;

/// The test's name in each line it prints.
constexpr const char *kName = "log_route";

}  // namespace

int main() {
  const prvsly::LogRoute uart = prvsly::RouteFor(LogDestination::Uart);
  Check(uart.serial && !uart.file, kName, "uart goes to the serial port only");
  const prvsly::LogRoute file = prvsly::RouteFor(LogDestination::File);
  Check(file.file && !file.serial, kName, "file goes to the log file only, not the serial port");
  const prvsly::LogRoute off = prvsly::RouteFor(LogDestination::Off);
  Check(!off.serial && !off.file, kName, "off goes nowhere");
  return prvsly::test::Finish();
}
