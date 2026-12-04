//
// gap_tally_test.cpp
//
// Tests the tally of the gaps between the front end's frames and ticks
// (emulator/previous/machine/gap_tally.hpp): no gap before the first time
// and after a restart, the median, the 99th percentile and the longest gap,
// the gaps of kLongGapSeconds and more, gaps longer than the buckets, and a
// take that starts the tally anew.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "emulator/previous/machine/gap_tally.hpp"

#include "core/testing/check.hpp"

#include <cstdint>
#include <optional>

namespace {

using prvsly::machine::GapFigures;
using prvsly::machine::GapTally;
using prvsly::machine::kLongGapSeconds;
using prvsly::test::Check;

constexpr const char *kName = "gap tally";
/// A frame's gap at 60 Hz, in seconds.
constexpr double kFrameSeconds = 1.0 / 60.0;
/// The gaps the percentile test notes: `100`, so its 99th percentile is the 99th gap in order.
constexpr int kGaps = 100;
/// A stall far longer than the buckets reach, in seconds.
constexpr double kStallSeconds = 0.4;
/// The milliseconds the stall comes to.
constexpr std::uint32_t kStallMilliseconds = 400;
/// The milliseconds a 60 Hz frame's gap of 16.7 ms rounds to.
constexpr std::uint32_t kFrameMilliseconds = 17;
/// A long gap's milliseconds in the percentile test.
constexpr std::uint32_t kLongMilliseconds = 120;
/// Milliseconds in a second.
constexpr double kMillisecondsPerSecond = 1000.0;

void TestFirstAndRestart() {
  GapTally tally;
  Check(!tally.Note(1.0).has_value(), kName, "the first time has no gap");
  const std::optional<double> gap = tally.Note(1.0 + kFrameSeconds);
  Check(gap.has_value() && *gap > kFrameSeconds - 1e-9 && *gap < kFrameSeconds + 1e-9, kName,
        "the second time's gap is the time since the first");
  tally.Restart();
  Check(!tally.Note(5.0).has_value(), kName, "the first time after a restart has no gap");
  const GapFigures figures = tally.Take();
  Check(figures.count == 1, kName, "a restart keeps the gaps noted before it and counts none across it");
}

void TestPercentiles() {
  GapTally tally;
  double now = 0.0;
  static_cast<void>(tally.Note(now));
  for (int gap = 0; gap < kGaps - 2; ++gap) {
    now += kFrameSeconds;
    static_cast<void>(tally.Note(now));
  }
  now += kLongMilliseconds / kMillisecondsPerSecond;
  static_cast<void>(tally.Note(now));
  now += kStallSeconds;
  static_cast<void>(tally.Note(now));
  const GapFigures figures = tally.Take();
  Check(figures.count == kGaps, kName, "every gap is counted");
  Check(figures.median_ms == kFrameMilliseconds, kName, "the median is the frames' gap, rounded to whole milliseconds");
  Check(figures.p99_ms == kLongMilliseconds, kName, "the 99th percentile is the 99th of 100 gaps in order");
  Check(figures.longest_ms == kStallMilliseconds, kName, "the longest gap is kept beyond the last bucket");
  Check(figures.long_count == 2, kName, "the two gaps of kLongGapSeconds and more are counted");
}

void TestTakeStartsAnew() {
  GapTally tally;
  static_cast<void>(tally.Note(0.0));
  static_cast<void>(tally.Note(kStallSeconds));
  static_cast<void>(tally.Take());
  const GapFigures empty = tally.Take();
  Check(empty.count == 0 && empty.longest_ms == 0 && empty.long_count == 0 && empty.p99_ms == 0, kName,
        "a take starts the tally anew");
  static_cast<void>(tally.Note(kStallSeconds + kFrameSeconds));
  Check(tally.Take().count == 1, kName, "a take keeps the last time, so the next gap counts");
}

void TestLongThreshold() {
  GapTally tally;
  static_cast<void>(tally.Note(0.0));
  static_cast<void>(tally.Note(kLongGapSeconds));
  static_cast<void>(tally.Note(kLongGapSeconds + kLongGapSeconds * 0.9));
  Check(tally.Take().long_count == 1, kName, "a gap of exactly kLongGapSeconds is long, one just under it is not");
}

}  // namespace

int main() {
  TestFirstAndRestart();
  TestPercentiles();
  TestTakeStartsAnew();
  TestLongThreshold();
  return prvsly::test::Finish();
}
