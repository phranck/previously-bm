/**
 * @file flip_pace_test.cpp
 * @brief Tests how flips are sorted by the refreshes between them
 *        (`flip_pace.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/picture/flip_pace.hpp"

#include "core/testing/check.hpp"

namespace {

using prvsly::FlipCounts;
using prvsly::FlipPace;
using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "flip pace";
/// The HVS's frame count mask: `63`.
constexpr unsigned kMask = 63;

/** @brief The first flip has none before it and is not counted. */
void TestFirstFlip() {
  FlipPace pace{kMask};
  pace.Note(10);
  const FlipCounts counts = pace.Take();
  Check(counts.next == 0 && counts.same == 0 && counts.later == 0, kName, "the first flip is not counted");
}

/** @brief Flips one, none and three refreshes apart land in their sums. */
void TestSorting() {
  FlipPace pace{kMask};
  pace.Note(10);
  pace.Note(11);
  pace.Note(12);
  pace.Note(12);
  pace.Note(15);
  const FlipCounts counts = pace.Take();
  Check(counts.next == 2, kName, "two flips came one refresh after the last");
  Check(counts.same == 1, kName, "one flip came in the last flip's refresh");
  Check(counts.later == 1, kName, "one flip came three refreshes later");
}

/** @brief A count that wraps past the mask is one refresh on. */
void TestWrap() {
  FlipPace pace{kMask};
  pace.Note(kMask);
  pace.Note(0);
  Check(pace.Take().next == 1, kName, "the count wrapping from 63 to 0 is the next refresh");
}

/** @brief `Take()` starts the sums anew, and `Restart()` skips the next flip. */
void TestTakeAndRestart() {
  FlipPace pace{kMask};
  pace.Note(1);
  pace.Note(2);
  static_cast<void>(pace.Take());
  Check(pace.Take().next == 0, kName, "a take starts the sums anew");
  pace.Restart();
  pace.Note(40);
  pace.Note(41);
  const FlipCounts counts = pace.Take();
  Check(counts.next == 1 && counts.later == 0, kName, "the flip after a restart is not counted against the one before");
}

}  // namespace

int main() {
  TestFirstFlip();
  TestSorting();
  TestWrap();
  TestTakeAndRestart();
  return prvsly::test::Finish();
}
