/**
 * @file prompt_rounds_test.cpp
 * @brief Tests the request for prompt rounds (`prompt_rounds.hpp`): none before the first traffic, one for `kPromptRoundsMicroseconds` after the last, and none after that.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/circle/prompt_rounds.hpp"
#include "core/testing/check.hpp"

#include <cstdint>

namespace {

using prvsly::kPromptRoundsMicroseconds;
using prvsly::NoteTraffic;
using prvsly::PromptRoundsHold;
using prvsly::PromptRoundsWanted;
using prvsly::YieldHoldingRounds;
using prvsly::test::Check;

constexpr const char *kName = "prompt rounds";
constexpr std::uint64_t kTraffic = 1000000;
constexpr std::uint64_t kLater = 1;

void TestRoundsAreWantedOnlyJustAfterTraffic() {
  Check(!PromptRoundsWanted(kTraffic), kName, "no rounds are wanted before any traffic");
  NoteTraffic(kTraffic);
  Check(PromptRoundsWanted(kTraffic), kName, "rounds are wanted at the moment of the traffic");
  Check(PromptRoundsWanted(kTraffic + kPromptRoundsMicroseconds - kLater), kName, "and until the window is over");
  Check(!PromptRoundsWanted(kTraffic + kPromptRoundsMicroseconds), kName, "and no longer once it is");
  NoteTraffic(kTraffic + kPromptRoundsMicroseconds);
  Check(PromptRoundsWanted(kTraffic + kPromptRoundsMicroseconds + kLater), kName, "newer traffic opens a window of its own");
}

void TestAHoldKeepsTheRoundsForAsLongAsItLives() {
  constexpr std::uint64_t kQuiet = 100 * kPromptRoundsMicroseconds + kTraffic;
  Check(!PromptRoundsWanted(kQuiet), kName, "a long quiet leaves no round wanted");
  {
    const PromptRoundsHold outer;
    const PromptRoundsHold inner;
    Check(PromptRoundsWanted(kQuiet), kName, "a hold wants the rounds with no traffic");
  }
  Check(!PromptRoundsWanted(kQuiet), kName, "and no longer once every hold is gone");
}

/// Whether the rounds were wanted during the last turn `RecordTurn()` stood for; `false` at the start.
bool g_bWantedInTurn = false;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): what a plain function pointer records

/// How many turns `RecordTurn()` stood for; `0` at the start.
int g_nTurns = 0;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): what a plain function pointer counts

/// The time the turns are looked at, long after any traffic: `100` windows past `kTraffic`.
constexpr std::uint64_t kQuietAfterTurns = 100 * kPromptRoundsMicroseconds + kTraffic;

/** @brief Stands for a turn of the scheduler: counts it and records whether the rounds are wanted during it. */
void RecordTurn() {
  ++g_nTurns;
  g_bWantedInTurn = PromptRoundsWanted(kQuietAfterTurns);
}

/** @brief Checks that `YieldHoldingRounds()` gives one turn and holds the rounds during it alone. */
void TestAYieldHoldsTheRoundsForItsTurn() {
  Check(!PromptRoundsWanted(kQuietAfterTurns), kName, "no round is wanted before the yield");
  YieldHoldingRounds(RecordTurn);
  Check(g_nTurns == 1 && g_bWantedInTurn, kName, "the yield gives one turn, with the rounds held during it");
  Check(!PromptRoundsWanted(kQuietAfterTurns), kName, "and lets them go once the turn is over");
}

}  // namespace

int main() {
  TestRoundsAreWantedOnlyJustAfterTraffic();
  TestAHoldKeepsTheRoundsForAsLongAsItLives();
  TestAYieldHoldsTheRoundsForItsTurn();
  return prvsly::test::Finish();
}
