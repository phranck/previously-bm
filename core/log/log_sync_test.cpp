//
// log_sync_test.cpp
//
// Tests when the log file is synced to the card (core/log/log_sync.hpp):
// while pieces are written, once the last sync is 3 s old; with nothing
// queued, once the file was written and the last sync is 500 ms old, and
// never for a file that is synced already, however long ago that was.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/log/log_sync.hpp"
#include "core/testing/check.hpp"

#include <chrono>

namespace {

using prvsly::test::Check;
using namespace std::chrono_literals;

void TestWhileWriting() {
  const char *name = "while writing";
  Check(!prvsly::log_sync::DueWhileWriting(2999ms), name, "not before 3 s since the last sync");
  Check(prvsly::log_sync::DueWhileWriting(3s), name, "at 3 s");
  Check(prvsly::log_sync::DueWhileWriting(1min), name, "and after");
}

void TestWhenIdle() {
  const char *name = "when idle";
  Check(!prvsly::log_sync::DueWhenIdle(true, 499ms), name, "not before 500 ms since the last sync");
  Check(prvsly::log_sync::DueWhenIdle(true, 500ms), name, "at 500 ms for a file written since");
  Check(!prvsly::log_sync::DueWhenIdle(false, 500ms), name, "never for a file synced already");
  Check(!prvsly::log_sync::DueWhenIdle(false, 1h), name, "however long ago its sync was");
}

}  // namespace

int main() {
  TestWhileWriting();
  TestWhenIdle();
  return prvsly::test::Finish();
}
