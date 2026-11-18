//
// spinlock.h
//
// Stands in for Circle's `CSpinLock` in the host tests of `tests/circle/`, as
// Circle builds it with `ARM_ALLOW_MULTI_CORE`, which Previously does: a lock
// that a second core waits for. Most tests run Circle's code on one thread,
// where the lock is always free. The heap allocator holds its lock around its
// free lists (`lib/heapallocator.cpp`), the network code around its queues and
// timers, and the property tags around the buffer all cores share
// (`lib/bcmpropertytags.cpp`), which the property tag test calls from two
// threads.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_TOOLS_PATCHES_SPINLOCK_H_
#define PRVSLY_TOOLS_PATCHES_SPINLOCK_H_

#include <circle/synchronize.h>

#include <mutex>

/// What a `CSpinLock` calls when a thread finds it taken, before that thread
/// waits for it; none, a null pointer, by default. The property tag test sets
/// it before its threads start, so its stand-in firmware knows that the second
/// core waits for the lock of the buffer all cores share.
inline void (*g_pSpinLockWaitHook)() = nullptr;

/// @brief Circle's spin lock, as a mutex: a second thread that wants it waits
/// until the first lets it go. Like Circle's, it is not recursive.
class CSpinLock {
 public:
  /// @brief Makes a lock, free at the start.
  /// @param targetLevel The highest level the lock is used from: `TASK_LEVEL`
  /// or `IRQ_LEVEL`, which is the default, as in Circle. The host has no
  /// interrupts to hold off, so the level changes nothing.
  explicit CSpinLock([[maybe_unused]] unsigned targetLevel = IRQ_LEVEL) {}

  /// @brief Takes the lock, and waits while another thread holds it, after
  /// calling `g_pSpinLockWaitHook` where one is set.
  void Acquire() {
    if (m_Lock.try_lock()) {
      return;
    }
    if (g_pSpinLockWaitHook != nullptr) {
      g_pSpinLockWaitHook();
    }
    m_Lock.lock();
  }

  /// @brief Lets the lock go; the caller holds it.
  void Release() { m_Lock.unlock(); }

 private:
  /// The lock itself; free at the start.
  std::mutex m_Lock;
};

#endif  // PRVSLY_TOOLS_PATCHES_SPINLOCK_H_
