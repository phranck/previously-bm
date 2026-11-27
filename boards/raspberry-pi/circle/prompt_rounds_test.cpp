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

}  // namespace

int main() {
  TestRoundsAreWantedOnlyJustAfterTraffic();
  TestAHoldKeepsTheRoundsForAsLongAsItLives();
  return prvsly::test::Finish();
}
