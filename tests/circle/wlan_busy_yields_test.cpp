/**
 * @file wlan_busy_yields_test.cpp
 * @brief Checks which turns Circle's Wi-Fi driver gives the other tasks are counted as turns after which it can go on
 *        at once (`p9proc_busy_yields()` in `addon/wlan/p9proc.cpp` of the pinned integration).
 *
 * The driver's Plan 9 layer gives the other tasks a turn (`CScheduler::Yield()`) in each of its locks and waits. After
 * a turn in `qlock()`, `qunlock()` and `canqlock()`, and in `tsleep()` with a condition, the driver can go on without
 * an interrupt, so these are counted. A turn in `sleep()` waits for an interrupt, and one in `tsleep()` with
 * `return0()` is a delay of the timer's ticks, so neither is. While the driver polls the chip for an interrupt
 * (`p9proc_idle()`, set around that poll in `intwait()` of `addon/wlan/ether4330.c`), no turn is counted, as that poll
 * is no exchange with the chip.
 *
 * The test builds the real `p9proc.cpp`. Its scheduler is this file's `CScheduler::Yield()`, which counts each turn and
 * then runs the step the case gives it, as another task would: it frees a lock, fulfills a condition or moves the
 * driver's tick on. The Circle commit before the change has neither `p9proc_busy_yields()` nor `p9proc_idle()`; this
 * file's weak definitions stand in for them there and count nothing, so the test builds from that commit and fails
 * (`tests/circle/red_run.py`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"

#include <circle/sched/scheduler.h>
#include <circle/sched/task.h>

#include <functional>

// The Plan 9 layer's headers define macros for short names such as `m`, `up` and `sleep`, so they come last.
#include <wlan/p9arch.h>
#include <wlan/p9proc.h>

/**
 * @brief The count under test, as `addon/wlan/p9proc.h` declares it where it exists, and as this file's weak
 *        definition below stands in for it where it does not.
 * @return How often the driver gave a turn after which it can go on at once; it wraps around.
 */
extern "C" unsigned p9proc_busy_yields(void);

/**
 * @brief Sets or clears that the driver polls the chip for an interrupt, as `addon/wlan/p9proc.h` declares it where it
 *        exists, and as this file's weak definition below stands in for it where it does not.
 * @param idle Nonzero while the driver polls, `0` once it stopped.
 */
extern "C" void p9proc_idle(int idle);

namespace {

using prvsly::test::Check;

constexpr const char *kName = "wlan busy yields";
/// The turns a case lets pass before its step frees the lock or fulfills the condition: `3`.
constexpr unsigned kTurnsUntilReady = 3;
/// The delay a case asks of `tsleep()` with `return0()`, in milliseconds: `30`, three of the driver's ticks of 10 ms
/// (`HZ` in `addon/wlan/p9arch.h`).
constexpr unsigned kDelayMilliseconds = 30;

/**
 * @brief Raw storage for Circle's scheduler, whose constructor needs a running system; only the member functions this
 *        file defines are called.
 */
struct SchedulerStorage {
  alignas(CScheduler) unsigned char bytes[sizeof(CScheduler)];  ///< The unconstructed scheduler.
};

SchedulerStorage g_scheduler;    ///< What `CScheduler::Get()` returns.
unsigned g_turns = 0;            ///< How often `CScheduler::Yield()` ran; `0` at the start, one more for each call.
std::function<void()> g_step;    ///< What runs at each turn after it is counted; empty, the default, for nothing.
machine_t g_machine{};           ///< The driver's machine, whose `ticks` the timer's interrupt counts; `0` at the start.
int g_ready = 0;                 ///< The condition `Ready()` reports; `0`, not met, at the start of each case.

/**
 * @brief The condition a case waits for.
 * @param param Unused, as the driver's conditions may ignore theirs.
 * @return `g_ready`: nonzero once the case's step fulfilled it.
 */
int Ready([[maybe_unused]] void *param) { return g_ready; }

/**
 * @brief Starts a case: the condition unmet, the tick and the turns as they are, and the case's step.
 * @param step What runs at each turn; empty for nothing.
 */
void StartCase(std::function<void()> step) {
  g_ready = 0;
  g_step = std::move(step);
}

/**
 * @brief A step that runs an action at the `kTurnsUntilReady`th turn after it is made.
 * @param action The action, such as freeing a lock.
 * @return The step.
 */
std::function<void()> AfterTurns(std::function<void()> action) {
  return [turns = 0U, action = std::move(action)]() mutable {
    if (++turns == kTurnsUntilReady) {
      action();
    }
  };
}

/** @brief What a case saw: the turns the driver gave and those of them it counted. */
struct Turns {
  unsigned given = 0;    ///< The calls of `CScheduler::Yield()`; `0` by default.
  unsigned counted = 0;  ///< The growth of `p9proc_busy_yields()`; `0` by default.
};

/**
 * @brief Runs a call of the driver's layer and says how many turns it gave and counted.
 * @param call The call.
 * @return Its turns.
 */
Turns Measure(const std::function<void()> &call) {
  const unsigned given = g_turns;
  const unsigned counted = p9proc_busy_yields();
  call();
  return {.given = g_turns - given, .counted = p9proc_busy_yields() - counted};
}

/** @brief A lock's turns are counted, whether the lock is free or held by another task until it frees it. */
void TestALocksTurnsAreCounted() {
  QLock lock_under_test{};
  StartCase({});
  const Turns free_lock = Measure([&] { qlock(&lock_under_test); });
  Check(lock_under_test.locked != 0 && free_lock.given == 1, kName, "qlock() of a free lock takes it after one turn");
  Check(free_lock.counted == free_lock.given, kName, "and counts that turn");

  const Turns release = Measure([&] { qunlock(&lock_under_test); });
  Check(lock_under_test.locked == 0 && release.given == 1, kName, "qunlock() frees it and gives one turn");
  Check(release.counted == release.given, kName, "and counts that turn");

  lock_under_test.locked = 1;
  StartCase(AfterTurns([&] { lock_under_test.locked = 0; }));
  const Turns held_lock = Measure([&] { qlock(&lock_under_test); });
  Check(lock_under_test.locked != 0 && held_lock.given == kTurnsUntilReady, kName,
        "qlock() of a held lock takes it at the turn after which another task freed it");
  Check(held_lock.counted == held_lock.given, kName, "and counts every turn it waited");

  StartCase({});
  const Turns refused = Measure([&] { Check(canqlock(&lock_under_test) == 0, kName, "canqlock() of a held lock fails"); });
  Check(refused.given == 1 && refused.counted == 1, kName, "and gives and counts one turn");
  lock_under_test.locked = 0;
  const Turns taken = Measure([&] { Check(canqlock(&lock_under_test) == 1, kName, "canqlock() of a free lock takes it"); });
  Check(taken.given == 0 && taken.counted == 0, kName, "without a turn");
}

/** @brief The turns of `tsleep()` with a condition are counted, as it polls until the condition holds. */
void TestAPollsTurnsAreCounted() {
  StartCase(AfterTurns([] { g_ready = 1; }));
  const Turns poll = Measure([] { tsleep(&up->sleep, Ready, nullptr, kDelayMilliseconds); });
  Check(poll.given == kTurnsUntilReady, kName, "tsleep() with a condition gives turns until the condition holds");
  Check(poll.counted == poll.given, kName, "and counts each of them");
}

/** @brief The turns of `sleep()`, which waits for an interrupt, and of a delay are not counted. */
void TestAWaitsTurnsAreNotCounted() {
  StartCase(AfterTurns([] { g_ready = 1; }));
  const Turns wait = Measure([] { sleep(&up->sleep, Ready, nullptr); });
  Check(wait.given == kTurnsUntilReady, kName, "sleep() gives turns until its condition holds");
  Check(wait.counted == 0, kName, "and counts none of them");

  StartCase([] { g_machine.ticks = g_machine.ticks + 1; });
  const Turns delay = Measure([] { tsleep(&up->sleep, return0, nullptr, kDelayMilliseconds); });
  Check(delay.given > kDelayMilliseconds * HZ / 1000, kName, "tsleep() with return0() gives turns until its ticks pass");
  Check(delay.counted == 0, kName, "and counts none of them");
}

/** @brief No turn is counted while the driver polls the chip for an interrupt, and they are counted again after it. */
void TestTurnsWhileIdleAreNotCounted() {
  QLock lock_under_test{};
  StartCase({});
  p9proc_idle(1);
  const Turns idle = Measure([&] {
    qlock(&lock_under_test);
    qunlock(&lock_under_test);
  });
  p9proc_idle(0);
  Check(idle.given == 2 && idle.counted == 0, kName, "while the driver is idle, its lock's two turns are not counted");

  const Turns busy = Measure([&] { qlock(&lock_under_test); });
  qunlock(&lock_under_test);
  Check(busy.given == 1 && busy.counted == 1, kName, "once it is no longer idle, they are counted again");
}

}  // namespace

/**
 * @brief The count of the Circle commit before the change, which has none: `0` at every call. The definition of
 *        `addon/wlan/p9proc.cpp`, where it exists, wins over this weak one at the link.
 * @return `0`.
 */
extern "C" __attribute__((weak)) unsigned p9proc_busy_yields(void) { return 0; }

/**
 * @brief The idle mark of the Circle commit before the change, which has none: does nothing. The definition of
 *        `addon/wlan/p9proc.cpp`, where it exists, wins over this weak one at the link.
 * @param idle Unused.
 */
extern "C" __attribute__((weak)) void p9proc_idle([[maybe_unused]] int idle) {}

/// The machine `addon/wlan/p9proc.cpp` reads its ticks from, which `p9arch.cpp` defines in Circle's build.
struct machine_t *m = &g_machine;

CScheduler *CScheduler::Get(void) {
  return reinterpret_cast<CScheduler *>(g_scheduler.bytes);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the class is only a name for the functions defined here
}

void CScheduler::Yield(void) {
  ++g_turns;
  if (g_step) {
    g_step();
  }
}

/**
 * @brief Runs the cases.
 * @return `0` when every check held, `1` when one failed.
 */
int main() {
  TestALocksTurnsAreCounted();
  TestAPollsTurnsAreCounted();
  TestAWaitsTurnsAreNotCounted();
  TestTurnsWhileIdleAreNotCounted();
  return prvsly::test::Finish();
}
