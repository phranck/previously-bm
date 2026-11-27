/**
 * @file host_calls.cpp
 * @brief What Previous's `host.h` asks of the machine: atomics, locks,
 *        mutexes, the clock and sleeping.
 *
 * Previous runs on one thread, the emulator's, and none of its parts that
 * start threads of their own are built: SLiRP's thread (`enet_slirp.c`) and
 * the SDL front end's repaint thread (`src/gui-sdl/`). The NeXTdimension's
 * i860 runs on the machine's spare core where it has one, and on that same
 * thread otherwise (`emulator/previous/dimension/i860.hpp`); its code takes
 * no lock and no mutex, and reaches the emulator's thread through atomics
 * alone. So a lock or a mutex is never wanted by two threads at once, and
 * one that is found held was taken twice by the one thread, which would wait
 * for ever: that is reported in the log, and the thread goes on. `host.h`'s
 * thread and semaphore calls are left out, since nothing that is built calls
 * them; a revision of Previous that does fails to link.
 *
 * The atomics are atomic all the same (SEI CERT CON02-C), through
 * `std::atomic_ref` on the int that `host.h`'s `atomic_int` holds.
 *
 * The clock and sleeping are the machine's (`host/clock.h`), and the time
 * slept goes to the profile (`emulator/previous/profile/profile.h`):
 * Previous keeps the NeXT to real time by sleeping (`timing.c`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/profile/profile.h"
#include "host/clock.h"
#include "host/log.h"
#include "host/spare_core.h"

#include <host.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <new>

/**
 * @brief A mutex of Previous's (`host.h`'s `mutex_t`).
 *
 * The built parts of SLiRP make one for their RPC servers and their DNS
 * (`slirp/rpc/rpc.c` and `slirp/rpc/dns.c` in Previous) and lock it around
 * their work.
 */
struct SDL_Mutex {
  /// Whether it is locked: `false` from `host_mutex_create()` and after
  /// `host_mutex_unlock()`, `true` after `host_mutex_lock()`. A lock while
  /// it is `true` logs `kMutexHeldTwice`.
  std::atomic<bool> held{false};
};

namespace {

/// A lock nobody holds: `0`, the value Previous gives its locks (`timing.c`'s
/// `timeLock` and `grab.c`'s `GrabSoundLock`) and `host_unlock()` stores.
constexpr int kFree = 0;
/// A lock that is held: `1`, what `host_lock()` stores. A lock it finds with
/// any value but `kFree` was held already, and the log hears
/// `kLockHeldTwice`.
constexpr int kHeld = 1;
/// The counter's ticks a second: `1000000`, so it counts microseconds.
/// `host_get_counter()` gives the time in them and
/// `host_get_counter_frequency()` gives this, by which Previous's timing
/// turns counts into microseconds; at `1000000` it takes them as they are
/// (`Timing_Reset` in `timing.c`). The disk totals turn seconds into
/// microseconds by the same factor (`kMicrosecondsPerSecond` in
/// `emulator/previous/machine/disk_tally.cpp`, which sits above this module
/// and so keeps a copy).
constexpr std::uint64_t kMicrosecondsPerSecond = 1000000;
/// The longest part of a sleep one `prvsly_sleep_us()` is given: 1 s, as
/// `1000000` microseconds. `prvsly_sleep_us()` takes an `unsigned`, which a
/// part of this size always fits, so a longer sleep is given to it in parts.
/// On the Pi each of its 1 ms steps tells core 0's watch that core 1 is
/// alive (`host/clock.h`), so no sleep reads as a stall.
constexpr std::uint64_t kLongestSleepPartUs = kMicrosecondsPerSecond;
/// The cores Previous is told it has besides a spare one: `1`, the one the
/// emulator has to itself. `host_num_cpus()` adds the spare core.
constexpr int kEmulatorCores = 1;
/// What the log says when a lock is taken by the thread that holds it:
/// `"Previous took a lock it already held"`.
constexpr const char *kLockHeldTwice = "Previous took a lock it already held";
/// What it says when a mutex is: `"Previous locked a mutex it already held"`.
constexpr const char *kMutexHeldTwice = "Previous locked a mutex it already held";

static_assert(alignof(int) >= std::atomic_ref<int>::required_alignment,
              "host.h's atomic_int and lock_t hold an int, which std::atomic_ref has to be able to use");

}  // namespace

extern "C" {

/**
 * @brief Takes a lock.
 *
 * The lock is taken whatever it held before, so the thread goes on even
 * when it took the lock already.
 *
 * @param lock The lock, `kFree` or `kHeld`; one found at any value but
 *        `kFree` is reported in the log as `kLockHeldTwice`. It holds
 *        `kHeld` afterwards.
 */
void host_lock(lock_t *lock) {
  if (std::atomic_ref<int>{*lock}.exchange(kHeld, std::memory_order_acquire) != kFree) {
    prvsly_log(kLockHeldTwice);
  }
}

/**
 * @brief Gives a lock back.
 * @param lock The lock, any value; it holds `kFree` afterwards.
 */
void host_unlock(lock_t *lock) {
  std::atomic_ref<int>{*lock}.store(kFree, std::memory_order_release);
}

/**
 * @brief Sets an atomic int.
 *
 * Previous's timing sets a display's count of vertical blanks back to `0`
 * with it as it reports them and at a reset (`Timing_ResetBlankCounter` in
 * `timing.c`).
 *
 * @param atomic The int.
 * @param newValue What it becomes, any `int`.
 * @return What it was.
 */
int host_atomic_set(atomic_int *atomic, int newValue) {
  return std::atomic_ref<int>{atomic->value}.exchange(newValue);
}

/**
 * @brief Reads an atomic int.
 * @param atomic The int.
 * @return What it holds.
 */
int host_atomic_get(atomic_int *atomic) {
  return std::atomic_ref<int>{atomic->value}.load();
}

/**
 * @brief Compares and swaps an atomic int.
 * @param atomic The int.
 * @param oldValue The value it must hold for a swap.
 * @param newValue What it becomes on success.
 * @return `1` when the swap happened, `0` when another value was there.
 */
int host_atomic_cas(atomic_int *atomic, int oldValue, int newValue) {  // NOLINT(bugprone-easily-swappable-parameters): Previous's host API orders the old value before the new one
  int expected = oldValue;
  return std::atomic_ref<int>{atomic->value}.compare_exchange_strong(expected, newValue) ? 1 : 0;
}

/**
 * @brief Adds to an atomic int; past `INT_MAX` it wraps, as
 *        `std::atomic`'s signed integers do.
 *
 * Previous's timing adds `1` to a display's count at each vertical blank
 * (`Timing_BlankCount` in `timing.c`).
 *
 * @param atomic The int.
 * @param value What is added, any `int`.
 * @return What it was.
 */
int host_atomic_add(atomic_int *atomic, int value) {
  return std::atomic_ref<int>{atomic->value}.fetch_add(value);
}

/**
 * @brief A new mutex, which Previous gives back to `host_mutex_destroy()`.
 * @return The mutex, unlocked; `NULL` if there is no memory for it, which
 *         the calls below take as a mutex that does nothing.
 */
mutex_t *host_mutex_create() {
  return new (std::nothrow) SDL_Mutex{};  // NOLINT(cppcoreguidelines-owning-memory): owned by Previous through host.h's C calls
}

/**
 * @brief Locks a mutex.
 *
 * The mutex is locked whatever it held before, so the thread goes on even
 * when it locked it already.
 *
 * @param mutex The mutex; nothing for `NULL`, and one locked already is
 *        reported in the log as `kMutexHeldTwice`.
 */
void host_mutex_lock(mutex_t *mutex) {
  if (mutex != nullptr && mutex->held.exchange(true, std::memory_order_acquire)) {
    prvsly_log(kMutexHeldTwice);
  }
}

/**
 * @brief Unlocks a mutex.
 * @param mutex The mutex, locked or not; nothing for `NULL`.
 */
void host_mutex_unlock(mutex_t *mutex) {
  if (mutex != nullptr) {
    mutex->held.store(false, std::memory_order_release);
  }
}

/**
 * @brief Frees a mutex `host_mutex_create()` made.
 * @param mutex The mutex, which is not used again; nothing for `NULL`.
 */
void host_mutex_destroy(mutex_t *mutex) {
  delete mutex;  // NOLINT(cppcoreguidelines-owning-memory): host_mutex_create()'s, given back by Previous
}

/**
 * @brief Sleeps, and adds the time slept to the profile as
 *        `PRVSLY_PROFILE_SLEEP`.
 *
 * Previous's timing sleeps through it while the NeXT runs ahead of real
 * time, until real time catches up (`Timing_Sync`, and `Timing_GetTime` as
 * it switches to real time, in `timing.c`).
 *
 * @param us Microseconds, from `0` up; `0` does not sleep. It is given to
 *        `prvsly_sleep_us()` in parts of at most `kLongestSleepPartUs`.
 */
void host_sleep_us(std::uint64_t us) {
  const double start = prvsly_time();
  std::uint64_t left = us;
  while (left > 0) {
    const std::uint64_t part = std::min(left, kLongestSleepPartUs);
    prvsly_sleep_us(static_cast<unsigned>(part));
    left -= part;
  }
  prvsly_profile_add(PRVSLY_PROFILE_SLEEP, prvsly_time() - start);
}

/**
 * @brief The time since the machine started, in the counter's ticks.
 *
 * Previous's timing measures real time by it, leaving out the time the
 * NeXT is paused (`timing.c`).
 *
 * @return Microseconds since the machine started (`prvsly_time()`), rounded
 *         down, from `0` up and never going back.
 */
std::uint64_t host_get_counter() {
  return static_cast<std::uint64_t>(prvsly_time() * static_cast<double>(kMicrosecondsPerSecond));
}

/**
 * @brief The counter's ticks a second.
 * @return `kMicrosecondsPerSecond`, `1000000`.
 */
std::uint64_t host_get_counter_frequency() {
  return kMicrosecondsPerSecond;
}

/**
 * @brief The cores Previous may use.
 *
 * Where it is more than `1`, Previous sets its setting for an i860 thread,
 * `bI860Thread`, each time its settings are applied
 * (`Configuration_CheckDimensionSettings()` in `configuration.c`), and the
 * NeXTdimension's i860 runs on the spare core
 * (`emulator/previous/dimension/i860.hpp`).
 *
 * @return `kEmulatorCores` and the spare core where the machine has one
 *         (`prvsly_spare_core_available()`): `2` on the Pi, `1` in the
 *         desktop simulator.
 */
int host_num_cpus() {
  return kEmulatorCores + prvsly_spare_core_available();
}

}  // extern "C"
