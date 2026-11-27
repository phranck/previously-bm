/**
 * @file rhythm_test.cpp
 * @brief Tests when something done every so often is due (`rhythm.hpp`): at once after a restart, at its pace after that, and without a burst after it fell behind.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-frame/rhythm.hpp"

namespace {

using prvsly::admin::Rhythm;
using prvsly::test::Check;

/// The suite's name in every check.
constexpr const char *kName = "rhythm";
/// The seconds between two times the rhythm under test is due: `0.5`.
constexpr double kEvery = 0.5;
/// The time the rhythm is restarted at, in seconds: `1000`.
constexpr double kStart = 1000.0;
/// How late the server's step comes for what is due, in seconds: `0.1`, less than one interval.
constexpr double kLate = 0.1;
/// How far behind a rhythm falls that nobody asked for a long time, in seconds: `100`.
constexpr double kLongAfter = 100.0;

/** @brief A restarted rhythm is due at once, and once done, not before one interval has passed. */
void TestDueAtOnceThenAfterAnInterval() {
  Rhythm rhythm{kEvery};
  rhythm.Restart(kStart);
  Check(rhythm.IsDue(kStart), kName, "a restarted rhythm is due at once");
  rhythm.Done(kStart);
  Check(!rhythm.IsDue(kStart + kEvery - kLate) && rhythm.IsDue(kStart + kEvery), kName, "and then one interval later, not before");
}

/** @brief A step that comes a little late does not move the time after it. */
void TestALateStepKeepsThePace() {
  Rhythm rhythm{kEvery};
  rhythm.Restart(kStart);
  rhythm.Done(kStart);
  rhythm.Done(kStart + kEvery + kLate);
  Check(!rhythm.IsDue(kStart + kEvery + kEvery - kLate) && rhythm.IsDue(kStart + kEvery + kEvery), kName,
        "done a little late, it is due again one interval after it was due, not after it was done");
}

/** @brief A rhythm that fell behind is due one interval from when it is done, not again at once. */
void TestFallingBehindSendsNoBurst() {
  Rhythm rhythm{kEvery};
  rhythm.Restart(kStart);
  const double later = kStart + kLongAfter;
  rhythm.Done(later);
  Check(!rhythm.IsDue(later) && rhythm.IsDue(later + kEvery), kName, "far behind, it is due one interval from now and does not catch up");
}

}  // namespace

/**
 * @brief Runs every rhythm test.
 * @return The check framework's result.
 */
int main() {
  TestDueAtOnceThenAfterAnInterval();
  TestALateStepKeepsThePace();
  TestFallingBehindSendsNoBurst();
  return prvsly::test::Finish();
}
