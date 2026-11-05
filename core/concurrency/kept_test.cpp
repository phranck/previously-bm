//
// kept_test.cpp
//
// Tests the outputs core 0 keeps back (core/concurrency/kept.hpp): a kept
// thing is destroyed only once it is idle, and nothing is kept for nothing.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/concurrency/kept.hpp"
#include "core/testing/check.hpp"

#include <memory>

namespace {

using prvsly::test::Check;

constexpr const char *kName = "kept";

/// What the container holds in these tests: a thing that is busy or idle,
/// and that counts its own destruction.
struct Thing {
  /// Whether it is still busy, which a device is while its transfer lasts;
  /// `false` by default.
  bool busy = false;
  /// Where its destruction is counted, `nullptr` by default.
  unsigned *destroyed = nullptr;

  /// Counts the destruction.
  ~Thing() {
    if (destroyed != nullptr) {
      ++*destroyed;
    }
  }
};

/// Whether a thing is idle, which is what `DropIdle()` asks.
bool IsIdle(const Thing &thing) { return !thing.busy; }

/// Makes a thing in place, so no temporary copy of it counts a destruction.
std::unique_ptr<Thing> MakeThing(bool busy, unsigned *destroyed) {
  std::unique_ptr<Thing> thing = std::make_unique<Thing>();
  thing->busy = busy;
  thing->destroyed = destroyed;
  return thing;
}

void TestKeepsWhileBusy() {
  unsigned destroyed = 0;
  prvsly::Kept<Thing> kept;
  kept.Keep(MakeThing(true, &destroyed));
  kept.DropIdle(IsIdle);
  Check(kept.Count() == 1 && destroyed == 0, kName, "a busy kept thing is not destroyed");
}

void TestDestroysOnceIdle() {
  unsigned destroyed = 0;
  prvsly::Kept<Thing> kept;
  std::unique_ptr<Thing> thing = MakeThing(true, &destroyed);
  Thing *view = thing.get();
  kept.Keep(std::move(thing));
  kept.DropIdle(IsIdle);
  const bool kept_while_busy = kept.Count() == 1 && destroyed == 0;
  view->busy = false;
  kept.DropIdle(IsIdle);
  Check(kept_while_busy && kept.Count() == 0 && destroyed == 1, kName,
        "a kept thing is destroyed by the first check that finds it idle, and not before");
}

void TestDropsOnlyTheIdle() {
  unsigned destroyed = 0;
  prvsly::Kept<Thing> kept;
  kept.Keep(MakeThing(true, &destroyed));
  kept.Keep(MakeThing(false, &destroyed));
  kept.DropIdle(IsIdle);
  Check(kept.Count() == 1 && destroyed == 1, kName, "of two kept things, only the idle one is destroyed");
}

void TestNothingKeptForNothing() {
  prvsly::Kept<Thing> kept;
  kept.Keep(nullptr);
  Check(kept.Count() == 0, kName, "keeping nothing keeps nothing");
}

}  // namespace

int main() {
  TestKeepsWhileBusy();
  TestDestroysOnceIdle();
  TestDropsOnlyTheIdle();
  TestNothingKeptForNothing();
  return prvsly::test::Finish();
}
