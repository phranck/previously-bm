//
// multicore.h
//
// Stands in for Circle's `CMultiCoreSupport` in the host tests of
// `tests/circle/`. The scheduler asks it which core a call runs on
// (`lib/sched/scheduler.cpp`), and so do the property tags, which note for
// each core whether it is in a request (`lib/bcmpropertytags.cpp`). Circle's
// own header reads an Arm register for that, which the host does not have, so
// here each thread of a test says which core it stands for.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_TESTS_CIRCLE_STUBS_MULTICORE_H_
#define PRVSLY_TESTS_CIRCLE_STUBS_MULTICORE_H_

/// @brief Circle's multi-core support, reduced to the number of the core the
/// calling thread stands for.
class CMultiCoreSupport {
 public:
  /// @brief The core the calling thread stands for.
  /// @return The number `SetThisCore()` gave this thread last: `0` for the
  /// core Circle's tasks run on, which is also what a thread that never
  /// called it gets, or `1` to `3` for a secondary core.
  static unsigned ThisCore() { return Core(); }

  /// @brief Makes the calling thread stand for a core.
  /// @param core The core's number: `0` for the core the tasks run on, `1` to
  /// `3` for a secondary core. The scheduler treats every number above `0`
  /// the same way, and the property tags keep one note for each number.
  static void SetThisCore(unsigned core) { Core() = core; }

 private:
  /// @brief The calling thread's core number.
  /// @return A reference to it; `0` at a thread's start.
  static unsigned &Core() {
    thread_local unsigned core = 0;
    return core;
  }
};

#endif  // PRVSLY_TESTS_CIRCLE_STUBS_MULTICORE_H_
