/**
 * @file i860_rest_test.cpp
 * @brief Tests when an i860 only waits and how long it then rests (`i860_rest.hpp`), with fingerprints and effects the test gives.
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/dimension/i860_rest.hpp"

#include "core/testing/check.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>

namespace {

using prvsly::dimension::I860Fingerprint;
using prvsly::dimension::I860Rest;
using prvsly::dimension::kRestFirstSpanCycles;
using prvsly::dimension::kRestHistory;
using prvsly::test::Check;

constexpr const char *kName = "i860 rest";

/// The longest span of the rests in these tests: four times the first, `4096` cycles, so a span doubles twice before it stays.
constexpr int kLongest = 4 * kRestFirstSpanCycles;
/// A longest span below the first one: `100` cycles.
constexpr int kShortLongest = 100;
/// The program counter of one fingerprint: `0x1111`. The others have this one and a small number more, so each differs from it.
constexpr std::uint32_t kHere = 0x1111;
/// The effects of an i860 that has had none: `0`.
constexpr std::uint64_t kNoEffect = 0;
/// The cycles a rest takes over in the test of the count: `48`.
constexpr int kOwed = 48;
/// The longest span an `int` holds: `2147483647` cycles.
constexpr int kLongestOfAll = std::numeric_limits<int>::max();
/// The rests in the test of that span: `40`, more than the `21` doublings from the first span that fit below it.
constexpr int kRestsToLongestOfAll = 40;

/** @brief What a batch's end is asked with, and how often its fingerprint was asked for. */
class Batches {
public:
  /**
   * @brief Asks after a batch whether the i860 only waits.
   * @param rest The rest.
   * @param effects The i860's effects so far.
   * @param place The program counter of its fingerprint, whose other values are all `0`.
   * @return What `I860Rest::OnlyWaits()` gave.
   */
  [[nodiscard]] bool End(I860Rest &rest, std::uint64_t effects, std::uint32_t place) { return End(rest, effects, place, 0); }

  /**
   * @brief Asks after a batch whether the i860 only waits, with a fingerprint of two values.
   * @param rest The rest.
   * @param effects The i860's effects so far.
   * @param place The program counter of its fingerprint.
   * @param status The `psr` of its fingerprint; every other value is `0`.
   * @return What `I860Rest::OnlyWaits()` gave.
   */
  [[nodiscard]] bool End(I860Rest &rest, std::uint64_t effects, std::uint32_t place, std::uint32_t status) {
    return rest.OnlyWaits(effects, [this, place, status] {
      ++m_Asked;
      I860Fingerprint fingerprint;
      fingerprint.words.at(I860Fingerprint::kPc) = place;
      fingerprint.words.at(I860Fingerprint::kPsr) = status;
      return fingerprint;
    });
  }

  /** @brief How often a fingerprint was asked for. @return The count, from `0`. */
  [[nodiscard]] int Asked() const { return m_Asked; }

private:
  int m_Asked = 0;  ///< The times a fingerprint was asked for; `0` at the start.
};

/**
 * @brief Finds a rest's span by letting cycles pass over it one at a time.
 * @param rest The rest, which rests.
 * @return The cycles that passed until `I860Rest::Pass()` said the span was over.
 */
int SpanOf(I860Rest &rest) {
  int cycles = 1;
  while (!rest.Pass(1)) {
    ++cycles;
  }
  return cycles;
}

/**
 * @brief Finds an i860 waiting and begins its rest: two batches that end alike, with no effect.
 * @param rest The rest, with nothing remembered.
 * @param batches The batches.
 * @param effects The i860's effects, as at the last batch's end or other.
 * @return Whether the second batch found the i860 waiting, after an effect the third.
 */
bool BeginRest(I860Rest &rest, Batches &batches, std::uint64_t effects) {
  // After an effect the first of these batches only notes it.
  const bool first = batches.End(rest, effects, kHere);
  const bool second = batches.End(rest, effects, kHere);
  const bool found = !first && (second || batches.End(rest, effects, kHere));
  rest.Begin(0);
  return found;
}

void TestRecognition() {
  {
    I860Rest rest{kLongest};
    Batches batches;
    Check(!batches.End(rest, kNoEffect, kHere), kName, "a first batch's end is no wait");
    Check(batches.End(rest, kNoEffect, kHere), kName, "a second batch that ends alike with no effect is one");
  }
  {
    I860Rest rest{kLongest};
    Batches batches;
    bool waits = false;
    for (std::uint32_t batch = 0; batch < 4 * kRestHistory; ++batch) {
      waits = batches.End(rest, kNoEffect, kHere + batch) || waits;
    }
    Check(!waits, kName, "batches that each end elsewhere are no wait, however many");
  }
  {
    I860Rest rest{kLongest};
    Batches batches;
    const bool first_round = batches.End(rest, kNoEffect, kHere) || batches.End(rest, kNoEffect, kHere + 1) || batches.End(rest, kNoEffect, kHere + 2);
    Check(!first_round && batches.End(rest, kNoEffect, kHere), kName, "a loop that comes round every third batch is found at the fourth");
  }
  {
    I860Rest rest{kLongest};
    Batches batches;
    const bool way_in = batches.End(rest, kNoEffect, kHere) || batches.End(rest, kNoEffect, kHere + 1) || batches.End(rest, kNoEffect, kHere + 2);
    Check(!way_in && batches.End(rest, kNoEffect, kHere + 1), kName, "a batch that ends where the last but one ended is a wait, whatever came before");
  }
  {
    I860Rest rest{kLongest};
    Batches batches;
    static_cast<void>(batches.End(rest, kNoEffect, kHere));
    Check(!batches.End(rest, kNoEffect, 0), kName, "an end with every value zero is no wait while only another end is remembered");
  }
  {
    I860Rest rest{kLongest};
    Batches batches;
    static_cast<void>(batches.End(rest, kNoEffect, kHere, 1));
    Check(!batches.End(rest, kNoEffect, kHere + 1, 0), kName, "an end with other values that add up to the same is no wait");
    Check(batches.End(rest, kNoEffect, kHere, 1), kName, "and one with the same values is");
  }
  {
    I860Rest rest{kLongest};
    Batches batches;
    static_cast<void>(batches.End(rest, kNoEffect, kHere));
    const int asked = batches.Asked();
    const bool after_effect = batches.End(rest, kNoEffect + 1, kHere);
    Check(!after_effect && batches.Asked() == asked, kName, "a batch with an effect is no wait though it ends alike, and its fingerprint is not asked for");
    Check(!batches.End(rest, kNoEffect + 1, kHere), kName, "and the effect empties what was remembered, so the next batch is no wait either");
    Check(batches.End(rest, kNoEffect + 1, kHere), kName, "but the one after it is");
  }
  {
    I860Rest rest{kLongest};
    Batches batches;
    bool waits = false;
    for (std::uint32_t batch = 0; batch < kRestHistory; ++batch) {
      waits = batches.End(rest, kNoEffect, kHere + batch) || waits;
    }
    Check(!waits && batches.End(rest, kNoEffect, kHere), kName, "a loop that comes round after as many batches as are remembered is found");
  }
  {
    I860Rest rest{kLongest};
    Batches batches;
    bool waits = false;
    for (std::uint32_t batch = 0; batch <= kRestHistory; ++batch) {
      waits = batches.End(rest, kNoEffect, kHere + batch) || waits;
    }
    Check(!waits && !batches.End(rest, kNoEffect, kHere), kName, "one batch more, and the first end is forgotten");
    Check(batches.End(rest, kNoEffect, kHere + 2), kName, "while a later one is still remembered");
  }
}

void TestSpans() {
  I860Rest rest{kLongest};
  Batches batches;
  Check(!rest.Resting(), kName, "a new one does not rest");
  const bool found = BeginRest(rest, batches, kNoEffect);
  Check(found && rest.Resting(), kName, "a rest begun rests");
  Check(SpanOf(rest) == kRestFirstSpanCycles, kName, "the first rest's span is the first span");
  Check(rest.Resting(), kName, "a span that has passed leaves the rest to whoever ends it");
  rest.End();
  Check(!rest.Resting(), kName, "a rest ended does not rest");

  Check(!batches.End(rest, kNoEffect, kHere), kName, "after a rest nothing is remembered, so the batch that follows is no wait");
  Check(batches.End(rest, kNoEffect, kHere), kName, "and the next one that ends alike is");
  rest.Begin(0);
  Check(SpanOf(rest) == 2 * kRestFirstSpanCycles, kName, "a rest with no effect since the last one has twice its span");
  rest.End();
  static_cast<void>(BeginRest(rest, batches, kNoEffect));
  const int third = SpanOf(rest);
  rest.End();
  static_cast<void>(BeginRest(rest, batches, kNoEffect));
  Check(third == kLongest && SpanOf(rest) == kLongest, kName, "the span doubles up to the longest and stays there");
  rest.End();

  const bool found_after_effect = BeginRest(rest, batches, kNoEffect + 1);
  Check(found_after_effect && SpanOf(rest) == kRestFirstSpanCycles, kName, "after an effect the span is the first again");
  rest.End();

  static_cast<void>(BeginRest(rest, batches, kNoEffect + 1));
  Check(rest.Pass(kLongest), kName, "cycles that pass beyond the span end it as well");
  rest.Forget();
  Check(!rest.Resting() && !batches.End(rest, kNoEffect + 1, kHere), kName, "forgetting ends the rest and what was remembered");
  static_cast<void>(batches.End(rest, kNoEffect + 1, kHere));
  rest.Begin(0);
  Check(SpanOf(rest) == kRestFirstSpanCycles, kName, "and the next rest's span is the first");
}

void TestShortLongestSpan() {
  I860Rest rest{kShortLongest};
  Batches batches;
  static_cast<void>(BeginRest(rest, batches, kNoEffect));
  const int first = SpanOf(rest);
  rest.End();
  static_cast<void>(BeginRest(rest, batches, kNoEffect));
  Check(first == kShortLongest && SpanOf(rest) == kShortLongest, kName, "a longest span below the first one is every rest's span");
}

/**
 * @brief Whether a rest's span is a number of cycles, found by two steps over it.
 * @param rest The rest, which rests with its whole span left.
 * @param cycles The span expected, above `0`.
 * @return `true` where the span has not passed one cycle before its end and has passed at it.
 */
bool SpanIs(I860Rest &rest, int cycles) { return !rest.Pass(cycles - 1) && rest.Pass(1); }

void TestLongestSpanOfAll() {
  I860Rest rest{kLongestOfAll};
  Batches batches;
  static_cast<void>(BeginRest(rest, batches, kNoEffect));
  bool doubles = SpanIs(rest, kRestFirstSpanCycles);
  rest.End();
  static_cast<void>(BeginRest(rest, batches, kNoEffect));
  doubles = doubles && SpanIs(rest, 2 * kRestFirstSpanCycles);
  rest.End();
  for (int count = 2; count < kRestsToLongestOfAll; ++count) {
    static_cast<void>(BeginRest(rest, batches, kNoEffect));
    rest.End();
  }
  static_cast<void>(BeginRest(rest, batches, kNoEffect));
  Check(doubles && SpanIs(rest, kLongestOfAll), kName, "with the longest span an int holds, the spans double up to it and none passes it");
}

void TestCyclesRested() {
  I860Rest rest{kLongest};
  Batches batches;
  Check(rest.Rested() == 0, kName, "a new one has rested no cycle");
  static_cast<void>(batches.End(rest, kNoEffect, kHere));
  static_cast<void>(batches.End(rest, kNoEffect, kHere));
  rest.Begin(kOwed);
  Check(rest.Rested() == kOwed, kName, "the cycles a rest takes over count as rested");
  Check(SpanOf(rest) == kRestFirstSpanCycles, kName, "and not against its span");
  Check(rest.Rested() == static_cast<std::uint64_t>(kOwed) + kRestFirstSpanCycles, kName, "the cycles that pass over a rest count as rested");
  rest.Forget();
  Check(rest.Rested() == static_cast<std::uint64_t>(kOwed) + kRestFirstSpanCycles, kName, "and stay counted when everything else is forgotten");
}

}  // namespace

int main() {
  TestRecognition();
  TestSpans();
  TestShortLongestSpan();
  TestLongestSpanOfAll();
  TestCyclesRested();
  return prvsly::test::Finish();
}
