//
// handoff_test.cpp
//
// Tests the pointer core 0 swaps and core 1 uses
// (core/concurrency/handoff.hpp), one step at a time on one thread: a use
// sees what was put in before it starts; core 0 learns that core 1 has left
// the old one at once without a use, only once a use that started before
// the swap ends, and as soon as core 1 has moved on to a use that started
// after it.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/concurrency/handoff.hpp"
#include "core/testing/check.hpp"

namespace {

using prvsly::test::Check;

constexpr const char *kName = "handoff";

/// What the handoff holds in these tests: an output, as core 1 would use it.
struct Output {
  /// Which output it is, any value; `0` by default.
  int number = 0;
};

/// The first output put in.
constexpr int kFirst = 1;
/// The output put in after it.
constexpr int kSecond = 2;

void TestEmpty() {
  prvsly::Handoff<Output> handoff;
  const prvsly::Handoff<Output>::Use use(handoff);
  Check(use.Get() == nullptr, kName, "a use before anything is put in finds nothing");
}

void TestNoUse() {
  prvsly::Handoff<Output> handoff;
  Output first{.number = kFirst};
  Output second{.number = kSecond};
  static_cast<void>(handoff.Publish(&first));
  const prvsly::Handoff<Output>::Swap swap = handoff.Publish(&second);
  Check(swap.given_up == &first, kName, "putting a new one in gives the old one back");
  Check(handoff.Left(swap), kName, "without a use, core 1 has left the old one at once");
}

void TestUseAcrossSwap() {
  prvsly::Handoff<Output> handoff;
  Output first{.number = kFirst};
  Output second{.number = kSecond};
  static_cast<void>(handoff.Publish(&first));
  prvsly::Handoff<Output>::Swap swap{};
  {
    const prvsly::Handoff<Output>::Use use(handoff);
    swap = handoff.Publish(&second);
    Check(use.Get() == &first, kName, "a use that started before the swap keeps the old one");
    Check(!handoff.Left(swap), kName, "while it lasts, core 1 has not left the old one");
  }
  Check(handoff.Left(swap), kName, "once it ends, core 1 has left the old one");
}

void TestUseAfterSwap() {
  prvsly::Handoff<Output> handoff;
  Output first{.number = kFirst};
  Output second{.number = kSecond};
  static_cast<void>(handoff.Publish(&first));
  const prvsly::Handoff<Output>::Swap swap = handoff.Publish(&second);
  const prvsly::Handoff<Output>::Use use(handoff);
  Check(use.Get() == &second && use.Get()->number == kSecond, kName, "a use that starts after the swap finds the new one");
  Check(handoff.Left(swap), kName, "and it doesn't keep core 0 from giving the old one up");
}

void TestNextUse() {
  prvsly::Handoff<Output> handoff;
  Output first{.number = kFirst};
  Output second{.number = kSecond};
  static_cast<void>(handoff.Publish(&first));
  prvsly::Handoff<Output>::Swap swap{};
  {
    const prvsly::Handoff<Output>::Use before(handoff);
    swap = handoff.Publish(&second);
  }
  const prvsly::Handoff<Output>::Use after(handoff);
  Check(after.Get() == &second && handoff.Left(swap), kName,
        "a use that ends and the next one that starts let core 0 give the old one up");
}

void TestEmptyAgain() {
  prvsly::Handoff<Output> handoff;
  Output first{.number = kFirst};
  static_cast<void>(handoff.Publish(&first));
  const prvsly::Handoff<Output>::Swap swap = handoff.Publish(nullptr);
  const prvsly::Handoff<Output>::Use use(handoff);
  Check(swap.given_up == &first && use.Get() == nullptr, kName, "putting nothing in leaves core 1 with nothing");
}

/// How often the waiting test asks whether its time has run out.
constexpr unsigned kExpiryPolls = 5;

void TestAwaitLeftReturnsWhenLeft() {
  prvsly::Handoff<Output> handoff;
  Output first{.number = kFirst};
  Output second{.number = kSecond};
  static_cast<void>(handoff.Publish(&first));
  const prvsly::Handoff<Output>::Swap swap = handoff.Publish(&second);
  unsigned polls = 0;
  const bool left = handoff.AwaitLeft(swap, [&polls]() {
    polls++;
    return false;
  });
  Check(left && polls == 0, kName, "with no use lasting, waiting returns at once and never asks whether time ran out");
}

void TestAwaitLeftGivesUpOnAStuckUse() {
  prvsly::Handoff<Output> handoff;
  Output first{.number = kFirst};
  Output second{.number = kSecond};
  static_cast<void>(handoff.Publish(&first));
  const prvsly::Handoff<Output>::Use stuck(handoff);
  const prvsly::Handoff<Output>::Swap swap = handoff.Publish(&second);
  unsigned polls = 0;
  const bool left = handoff.AwaitLeft(swap, [&polls]() { return ++polls >= kExpiryPolls; });
  Check(!left && polls == kExpiryPolls, kName, "a use that never ends makes waiting give up once time has run out");
  Check(stuck.Get() == &first, kName, "the use that never ends keeps the old one it found");
}

}  // namespace

int main() {
  TestEmpty();
  TestNoUse();
  TestUseAcrossSwap();
  TestUseAfterSwap();
  TestNextUse();
  TestEmptyAgain();
  TestAwaitLeftReturnsWhenLeft();
  TestAwaitLeftGivesUpOnAStuckUse();
  return prvsly::test::Finish();
}
