//
// clock_set_test.cpp
//
// Tests what counts as a clock that was set (core/network/clock_set.hpp): a
// clock counting from 1970 isn't, one at the first moment Previously could
// have run, or later, is.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/network/clock_set.hpp"
#include "core/testing/check.hpp"

namespace {

using prvsly::test::Check;

void TestClockIsSet() {
  const char *name = "clock is set";
  Check(!prvsly::ClockIsSet(0) && !prvsly::ClockIsSet(3), name, "a clock counting seconds since the Pi started isn't");
  Check(!prvsly::ClockIsSet(prvsly::kFirstSetClockSeconds - 1), name, "a second before the first moment isn't");
  Check(prvsly::ClockIsSet(prvsly::kFirstSetClockSeconds), name, "the first moment is");
  Check(prvsly::ClockIsSet(prvsly::kFirstSetClockSeconds * 2), name, "a later time is");
}

}  // namespace

int main() {
  TestClockIsSet();
  return prvsly::test::Finish();
}
