//
// timer_counter_wrap_test.cpp
//
// Tests the conversion in Circle's real timer.h that turns a count of the
// CPU's counter into clock ticks of CLOCKHZ, which CTimer::GetClockTicks()
// and CTimer::GetClockTicks64() return on a 64-bit build with
// USE_PHYSICAL_COUNTER. The conversion must equal the exact quotient
// count * CLOCKHZ / frequency, modulo 2^64, for every count: before, at and
// after the count from which count * CLOCKHZ no longer fits 64 bits, and at
// the largest count.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/timer.h>

#include <cstdint>

#include "core/testing/check.hpp"

namespace {

using prvsly::test::Check;

/// @brief The name every check of this test prints.
constexpr const char *kName = "Circle counter to clock ticks";

/// @brief A counter of 54 MHz, the frequency Circle's AArch32 build checks for on a Raspberry Pi 4 (`lib/timer.cpp`).
constexpr std::uint64_t kFrequency54MHz = 54000000;

/// @brief A counter of 19.2 MHz, the frequency Circle's AArch32 build checks for up to a Raspberry Pi 3.
constexpr std::uint64_t kFrequency19MHz = 19200000;

/// @brief A counter of 32768 Hz, slower than `CLOCKHZ`, so that a count makes more than one tick.
constexpr std::uint64_t kFrequencySlow = 32768;

/// @brief The highest frequency the conversion takes: above it, the remainder's product leaves 64 bits.
constexpr std::uint64_t kFrequencyHighest = UINT64_MAX / CLOCKHZ;

/// @brief The first count whose product with `CLOCKHZ` does not fit 64 bits, 18446744073710.
constexpr std::uint64_t kFirstWrappingCount = UINT64_MAX / CLOCKHZ + 1;

/// @brief Unsigned 128-bit arithmetic, which holds the product of every count with `CLOCKHZ`.
__extension__ using Wide = unsigned __int128;

/**
 * @brief The exact clock ticks of a count, modulo 2^64.
 * @param count The count of the counter, any value.
 * @param frequency The counts per second of the counter, from `1`.
 * @return `count * CLOCKHZ / frequency`, computed in 128 bits and cut to the low 64.
 */
std::uint64_t Exact(std::uint64_t count, std::uint64_t frequency) {
  return static_cast<std::uint64_t>(static_cast<Wide>(count) * CLOCKHZ / frequency);
}

/**
 * @brief Checks Circle's conversion of one count against the exact quotient.
 * @param count The count of the counter.
 * @param frequency The counts per second of the counter.
 * @param what What the check expects, for its line.
 */
void CheckCount(std::uint64_t count, std::uint64_t frequency, const char *what) {
  Check(CTimer::CounterToClockTicks(count, frequency) == Exact(count, frequency), kName, what);
}

/// @brief Checks a 54 MHz counter from its first count past the count at which the product leaves 64 bits.
void Test54MHz() {
  CheckCount(0, kFrequency54MHz, "at 54 MHz a count of 0 is 0 ticks");
  CheckCount(kFrequency54MHz - 1, kFrequency54MHz, "at 54 MHz the last count of the first second converts");
  CheckCount(kFrequency54MHz, kFrequency54MHz, "at 54 MHz one second is CLOCKHZ ticks");
  CheckCount(kFirstWrappingCount - 1, kFrequency54MHz, "at 54 MHz the count before the product leaves 64 bits converts");
  CheckCount(kFirstWrappingCount, kFrequency54MHz, "at 54 MHz the count at which the product leaves 64 bits converts");
  CheckCount(kFirstWrappingCount + 1, kFrequency54MHz, "at 54 MHz the count after it converts");
  CheckCount(2 * kFirstWrappingCount, kFrequency54MHz, "at 54 MHz twice that count converts");
  CheckCount(UINT64_MAX, kFrequency54MHz, "at 54 MHz the largest count converts");
  Check(CTimer::CounterToClockTicks(kFirstWrappingCount, kFrequency54MHz) >=
            CTimer::CounterToClockTicks(kFirstWrappingCount - 1, kFrequency54MHz),
        kName, "at 54 MHz the ticks do not go back where the product leaves 64 bits");
}

/// @brief Checks a 19.2 MHz counter around the count at which the product leaves 64 bits and at the largest count.
void Test19MHz() {
  CheckCount(kFrequency19MHz, kFrequency19MHz, "at 19.2 MHz one second is CLOCKHZ ticks");
  CheckCount(kFirstWrappingCount - 1, kFrequency19MHz, "at 19.2 MHz the count before the product leaves 64 bits converts");
  CheckCount(kFirstWrappingCount, kFrequency19MHz, "at 19.2 MHz the count at which the product leaves 64 bits converts");
  CheckCount(UINT64_MAX, kFrequency19MHz, "at 19.2 MHz the largest count converts");
}

/// @brief Checks a counter slower than `CLOCKHZ`, one of exactly `CLOCKHZ`, and the highest frequency the conversion takes.
void TestOtherFrequencies() {
  CheckCount(kFirstWrappingCount, kFrequencySlow, "a counter slower than CLOCKHZ converts where the product leaves 64 bits");
  CheckCount(UINT64_MAX, kFrequencySlow, "a counter slower than CLOCKHZ wraps only with the ticks themselves");
  CheckCount(UINT64_MAX, kFrequencyHighest, "the highest frequency the conversion takes converts the largest count");
  CheckCount(UINT64_MAX, CLOCKHZ, "a counter of CLOCKHZ returns its count");
}

}  // namespace

int main() {
  Test54MHz();
  Test19MHz();
  TestOtherFrequencies();
  return prvsly::test::Finish();
}
