//
// timer_clock_ticks_test.cpp
//
// Tests the clock functions of Circle's real lib/timer.cpp as a 64-bit build
// with USE_PHYSICAL_COUNTER makes them, which every Raspberry Pi 4 and 5 build
// is. CTimer::GetClockTicks() and CTimer::GetClockTicks64() read the host's
// own counter and its frequency, as they read the Pi's. Each must return the
// ticks of a count read just before and of one read just after it, or of one
// in between.
//
// The test reads the counter registers of an AArch64 host, which macOS lets a
// program read. A Mac's counter runs at 1 GHz from the Mac's start, so it
// passes 2^64 / CLOCKHZ counts, from which count * CLOCKHZ leaves 64 bits,
// 5 hours and 7 minutes after it. On a Mac that has run longer the test shows
// that both functions convert past that count. It only uses functions that
// Circle's timer has had all along, so it also builds without the change it
// tests. timer_counter_wrap_test.cpp tests the conversion itself at the counts
// around that point on every host.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/timer.h>

#include <cstdint>

#include "core/testing/check.hpp"
#include "tests/circle/exact_clock_ticks.hpp"

namespace {

using prvsly::test::Check;
using prvsly::test::ExactClockTicks;

/// @brief The name every check of this test prints.
constexpr const char *kName = "Circle clock ticks from the counter";

/**
 * @brief Reads the host's counter, as `GetClockTicks()` and `GetClockTicks64()` read the Pi's.
 * @return The count of `CNTPCT_EL0`, read after an `isb` so that it is not read ahead of the code before it.
 */
std::uint64_t ReadCounter() {
  std::uint64_t count = 0;
  asm volatile("isb\n\tmrs %0, CNTPCT_EL0" : "=r"(count) : : "memory");
  return count;
}

/**
 * @brief Reads the frequency of the host's counter.
 * @return The counts per second of `CNTFRQ_EL0`.
 */
std::uint64_t ReadFrequency() {
  std::uint64_t frequency = 0;
  asm volatile("mrs %0, CNTFRQ_EL0" : "=r"(frequency));
  return frequency;
}

/// @brief Calls both clock functions of the real `lib/timer.cpp` between two reads of the host's counter, and
/// checks that each returns the ticks of a count in between.
void TestClockFunctions() {
  const std::uint64_t frequency = ReadFrequency();
  const std::uint64_t before = ExactClockTicks(ReadCounter(), frequency);
  const std::uint64_t ticks64 = CTimer::GetClockTicks64();
  const unsigned ticks = CTimer::GetClockTicks();
  const std::uint64_t after = ExactClockTicks(ReadCounter(), frequency);
  Check(before <= ticks64 && ticks64 <= after, kName, "GetClockTicks64() returns the ticks of the counter");
  // GetClockTicks() returns the low 32 bits of the ticks, which may wrap between the two reads.
  const auto low_before = static_cast<unsigned>(before);
  Check(ticks - low_before <= static_cast<unsigned>(after - before), kName,
        "GetClockTicks() returns the low 32 bits of the ticks of the counter");
}

}  // namespace

int main() {
  TestClockFunctions();
  return prvsly::test::Finish();
}
