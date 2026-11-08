//
// spinlock.h
//
// Single-threaded stand-in for Circle's CSpinLock in the clock tests.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_PATCHES_CLOCK_STUBS_SPINLOCK_H_
#define PRVSLY_PATCHES_CLOCK_STUBS_SPINLOCK_H_

#include <circle/synchronize.h>

class CSpinLock {
 public:
  explicit CSpinLock([[maybe_unused]] unsigned targetLevel = IRQ_LEVEL) {}
  void Acquire() {}
  void Release() {}
};

#endif  // PRVSLY_PATCHES_CLOCK_STUBS_SPINLOCK_H_
