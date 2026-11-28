//
// turn_test.cpp
//
// Tests of core/concurrency/turn.hpp: one holder at a time, TryTake() does not
// wait for one, Take() does, TakeUntil() does until its wait is over, and the
// turn is free again when it ends. The other core is played by a thread.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/concurrency/turn.hpp"
#include "core/testing/check.hpp"

#include <atomic>
#include <chrono>
#include <thread>

namespace {

using prvsly::test::Check;

constexpr const char *kName = "turn";

/// How long the other thread holds the turn: `50` ms.
constexpr std::chrono::milliseconds kHold{50};
/// How many times a wait that is over is asked before it says so: `3`, so a give up is seen after several looks.
constexpr int kLooksUntilOver = 3;

/**
 * @brief A wait that never ends.
 * @return `false`, always.
 */
bool Never() { return false; }

}  // namespace

int main() {
  std::atomic_flag busy;
  {
    const prvsly::Turn first = prvsly::Turn::TryTake(busy);
    const prvsly::Turn second = prvsly::Turn::TryTake(busy);
    Check(first.Held(), kName, "a free turn is taken");
    Check(!second.Held(), kName, "a turn somebody has is not");
  }
  {
    const prvsly::Turn again = prvsly::Turn::TryTake(busy);
    Check(again.Held(), kName, "a turn that ended is free again");
  }
  {
    const prvsly::Turn free_turn = prvsly::Turn::TakeUntil(busy, Never);
    Check(free_turn.Held(), kName, "TakeUntil() takes a free turn");
  }
  {
    const prvsly::Turn holder = prvsly::Turn::TryTake(busy);
    int looks = 0;
    const prvsly::Turn given_up = prvsly::Turn::TakeUntil(busy, [&looks] { return ++looks >= kLooksUntilOver; });
    Check(!given_up.Held() && looks == kLooksUntilOver, kName, "TakeUntil() gives up once its wait is over");
    const prvsly::Turn still_held = prvsly::Turn::TryTake(busy);
    Check(holder.Held() && !still_held.Held(), kName, "the holder keeps the turn TakeUntil() gave up on");
  }

  std::atomic<bool> taken{false};
  std::atomic<bool> given_back{false};
  std::thread other([&] {
    const prvsly::Turn turn = prvsly::Turn::Take(busy);
    taken.store(true);
    std::this_thread::sleep_for(kHold);
    given_back.store(true);
  });
  while (!taken.load()) {
    std::this_thread::yield();
  }
  {
    const prvsly::Turn skipped = prvsly::Turn::TryTake(busy);
    Check(!skipped.Held(), kName, "TryTake() does not wait for the other thread's turn");
  }
  {
    const prvsly::Turn waited = prvsly::Turn::Take(busy);
    Check(waited.Held() && given_back.load(), kName, "Take() waits until the other thread gives it back");
  }
  other.join();

  taken.store(false);
  given_back.store(false);
  std::thread holder([&] {
    const prvsly::Turn turn = prvsly::Turn::Take(busy);
    taken.store(true);
    std::this_thread::sleep_for(kHold);
    given_back.store(true);
  });
  while (!taken.load()) {
    std::this_thread::yield();
  }
  {
    const prvsly::Turn waited = prvsly::Turn::TakeUntil(busy, Never);
    Check(waited.Held() && given_back.load(), kName, "TakeUntil() waits until the other thread gives it back while its wait is not over");
  }
  holder.join();
  return prvsly::test::Finish();
}
