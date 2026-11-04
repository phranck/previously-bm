//
// spinlock.h
//
// Stands in for Circle's `CSpinLock` in the host tests of `patches/circle/`,
// which run Circle's code on one thread, so the lock has nothing to hold
// off. The heap allocator holds its lock around its free lists
// (`lib/heapallocator.cpp`), the network code around its queues and timers.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_TOOLS_PATCHES_SPINLOCK_H_
#define PRVSLY_TOOLS_PATCHES_SPINLOCK_H_

#include <circle/synchronize.h>

/// @brief Circle's spin lock, without the lock: the tests have one thread.
class CSpinLock {
 public:
  /// @brief Makes a lock.
  /// @param targetLevel The highest level the lock is used from: `TASK_LEVEL`
  /// or `IRQ_LEVEL`, which is the default, as in Circle. The lock has nothing
  /// to hold off, so the level changes nothing.
  explicit CSpinLock([[maybe_unused]] unsigned targetLevel = IRQ_LEVEL) {}

  /// @brief Takes the lock, which nothing else wants; does nothing.
  void Acquire() {}

  /// @brief Lets the lock go; does nothing.
  void Release() {}
};

#endif  // PRVSLY_TOOLS_PATCHES_SPINLOCK_H_
