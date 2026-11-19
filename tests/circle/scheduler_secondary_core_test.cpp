/**
 * @file scheduler_secondary_core_test.cpp
 * @brief Checks that Circle's scheduler switches tasks for core 0 alone: a
 *        yield, a sleep or a wait for an event that is set on a secondary
 *        core leaves the tasks as they are and is counted, the first call
 *        from each place is logged, and a call there that needs a task stops
 *        the system with a message that names the place of the call.
 *
 * The test builds Circle's real `lib/sched/scheduler.cpp`,
 * `synchronizationevent.cpp`, `mutex.cpp`, `semaphore.cpp` and `task.cpp`,
 * and runs them under ThreadSanitizer. Each thread says which core it stands
 * for (`tests/circle/sched_stubs/circle/multicore.h`), so the scheduler's own
 * question, which core a call runs on, gets the answer the test chose. The
 * test builds twice: with Circle's `assert()` checks, as Circle builds by
 * default, and with `NDEBUG`, where the checks Circle makes in every build
 * are the only ones left.
 *
 * `TaskSwitch()`, Circle's assembly routine, is this file's: it counts the
 * switch and returns, so the caller goes on as the task the scheduler chose,
 * and no task runs on the stack Circle gives it. A `LogPanic` message, which
 * halts every core on the board, throws `TPanic` here, so a call that has to
 * panic never goes on.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"

#include <circle/logger.h>
#include <circle/memory.h>
#include <circle/multicore.h>
#include <circle/sched/mutex.h>
#include <circle/sched/scheduler.h>
#include <circle/sched/semaphore.h>
#include <circle/sched/synchronizationevent.h>
#include <circle/sched/task.h>
#include <circle/timer.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <latch>
#include <mutex>
#include <string>
#include <thread>
#include <utility>

namespace {

/// The core Circle's tasks run on: `0`.
constexpr unsigned kTaskCore = 0;
/// A secondary core: `1`, the first of them.
constexpr unsigned kSecondaryCore = 1;
/// Another secondary core: `2`.
constexpr unsigned kOtherSecondaryCore = 2;
/// How the scheduler's messages name `kSecondaryCore`: `"core 1"`.
constexpr const char *kSecondaryCoreName = "core 1";
/// How the scheduler's messages name `kOtherSecondaryCore`: `"core 2"`.
constexpr const char *kOtherSecondaryCoreName = "core 2";
/// The microseconds in a millisecond: `1000`.
constexpr unsigned kMicroSecondsPerMilliSecond = 1000;
/// The microseconds in a second: `1000000`.
constexpr unsigned kMicroSecondsPerSecond = 1000000;
/// How long the test sleeps with `usSleep()`, in microseconds: `500`.
constexpr unsigned kSleepMicroSeconds = 500;
/// How long the test sleeps with `MsSleep()`, in milliseconds: `2`.
constexpr unsigned kSleepMilliSeconds = 2;
/// How long the test sleeps with `Sleep()`, in seconds: `1`.
constexpr unsigned kSleepSeconds = 1;
/// A `Sleep()` the scheduler splits, in seconds: `3600`, twice the 1800
/// seconds it sleeps in one step.
constexpr unsigned kLongSleepSeconds = 3600;
/// A sleep of no time, in any of the sleep methods' units: `0`.
constexpr unsigned kNoTime = 0;
/// The places `TestSecondaryCoreSleep()` sleeps from: `7`, one for each
/// call there, so the first sleep from each of them is logged.
constexpr unsigned kSleepPlaces = 7;
/// How the scheduler's warning names a yield: `"Yield"`.
constexpr const char *kYieldCall = "Yield";
/// How the scheduler's warning names a sleep with `usSleep()`: `"usSleep"`.
constexpr const char *kMicroSleepCall = "usSleep";
/// How the scheduler's warning names a wait for an event that is set:
/// `"Wait for a set event"`.
constexpr const char *kSetEventWaitCall = "Wait for a set event";
/// How the scheduler's panic names a wait: `"Wait"`.
constexpr const char *kWaitCall = "Wait";
/// How the scheduler's panic names the question for the current task:
/// `"GetCurrentTask"`.
constexpr const char *kCurrentTaskCall = "GetCurrentTask";
/// How the scheduler's panic names the making of a task: `"New task"`.
constexpr const char *kNewTaskCall = "New task";
/// How the scheduler's panic names the end of a task: `"Terminate"`.
constexpr const char *kTerminateCall = "Terminate";
/// How the scheduler's panic names the wait for a task's end:
/// `"WaitForTermination"`.
constexpr const char *kWaitForTerminationCall = "WaitForTermination";
/// The timeout of the test's waits with one, in microseconds: `1000`.
constexpr unsigned kWaitMicroSeconds = 1000;
/// How many times each core yields while the others do: `20000`, enough for
/// the three threads to overlap under ThreadSanitizer.
constexpr unsigned kYieldsPerCore = 20000;
/// The cores that yield at the same time as core 0 in that case: `2`.
constexpr unsigned kYieldingSecondaryCores = 2;
/// How many times a secondary core yields from one place in a row: `3`.
constexpr unsigned kRepeatedYields = 3;
/// How many places of calls on a secondary core the scheduler logs:
/// `MAX_SECONDARY_CORE_CALLERS`, `16` in Circle.
constexpr unsigned kLoggedPlaces = MAX_SECONDARY_CORE_CALLERS;
/// The new places `TestCallersBeyondTheLimit()` yields from:
/// `kLoggedPlaces + 1`, one more than the scheduler logs.
constexpr unsigned kNewPlaces = kLoggedPlaces + 1;
/// How the scheduler's messages introduce the return address:
/// `"return address 0x"`, followed by its hex digits.
constexpr const char *kReturnAddressMark = "return address 0x";
/// The base of the return address's digits: `16`.
constexpr int kHexBase = 16;
/// How far after `MarkCallSite()`'s own return address the return address of
/// the next call may lie, in bytes: `64`. The two calls follow each other in
/// one function, a few instructions apart, while the code of Circle's
/// classes lies in their own objects, far from the test's.
constexpr std::uintptr_t kCallSiteBytes = 64;

/// How many times `TaskSwitch()` ran since the program's start; `0` then.
std::atomic<unsigned> g_Switches{0};

/// The return address of the last `MarkCallSite()`, which is the place of
/// the call that follows it; `nullptr` before the first.
const void *g_CallSite = nullptr;

/// Whether each of the places of `YieldFromPlace()` yielded; all `false` at
/// the start. The store after the yield keeps the yield from being the last
/// call of its place, which the compiler could turn into a jump that returns
/// to the caller of the place.
std::array<bool, kNewPlaces> g_PlaceYielded{};

/// How many times `YieldFromOnePlace()` yielded; `0` at the start. The
/// store after the yield keeps the yield from being the function's last
/// call, which the compiler could turn into a jump that returns to the
/// function's caller.
unsigned g_OnePlaceYields = 0;

/// How many times `YieldFromSharedPlace()` yielded; `0` at the start. It is
/// atomic because two threads count in it, and the store after the yield
/// keeps the yield from being the function's last call.
std::atomic<unsigned> g_SharedPlaceYields{0};

/** @brief What the scheduler logged since the program's start. */
struct TLog {
  /// The `LogWarning` messages; default `0`.
  unsigned warnings = 0;
  /// The `LogPanic` messages; default `0`.
  unsigned panics = 0;
  /// The last `LogWarning` message; default empty.
  std::string warning;
  /// The last `LogPanic` message; default empty.
  std::string panic;
};

/// Guards `g_Log`, which every core's thread may write; free at the start.
std::mutex g_LogLock;
/// What the scheduler logged; `Log()` reads it.
TLog g_Log;

/**
 * @brief Thrown for a `LogPanic` message, in the place of the halt of every
 *        core that message ends with on the board.
 */
struct TPanic {};

/**
 * @brief Takes a message of the logger: counts a warning or a panic and keeps
 *        its text.
 * @param source Who logs it; unused, as only the scheduler logs here.
 * @param severity How serious it is, any `TLogSeverity`. `LogWarning` and
 *        `LogPanic` are counted, and `LogPanic` throws `TPanic` after that.
 * @param message The message with its arguments put in.
 */
void TakeMessage([[maybe_unused]] const char *source, TLogSeverity severity, const char *message) {
  {
    const std::lock_guard<std::mutex> guard(g_LogLock);
    if (severity == LogWarning) {
      g_Log.warnings++;
      g_Log.warning = message;
    }
    if (severity == LogPanic) {
      g_Log.panics++;
      g_Log.panic = message;
    }
  }
  if (severity == LogPanic) {
    throw TPanic{};
  }
}

/**
 * @brief Reads what the scheduler logged.
 * @return A copy of `g_Log` as it is now.
 */
TLog Log() {
  const std::lock_guard<std::mutex> guard(g_LogLock);
  return g_Log;
}

/**
 * @brief Notes the place of the call that follows it in the same function:
 *        its own return address, which `NamesCallSite()` compares with the
 *        one a message of the scheduler names.
 */
[[gnu::noinline]] void MarkCallSite() { g_CallSite = __builtin_return_address(0); }

/**
 * @brief Whether a message names a core and the place of the call after the
 *        last `MarkCallSite()`, and so not a place inside one of Circle's
 *        classes that the call went through.
 * @param message A message of the scheduler.
 * @param core How the message has to name the core, such as
 *        `kSecondaryCoreName`.
 * @return `true` if it holds @p core and a return address at most
 *         `kCallSiteBytes` after `g_CallSite`.
 */
bool NamesCallSite(const std::string &message, const char *core) {
  const std::size_t mark = message.find(kReturnAddressMark);
  if (mark == std::string::npos || message.find(core) == std::string::npos) {
    return false;
  }
  const char *const digits = message.c_str() + mark + std::strlen(kReturnAddressMark);
  const auto address = static_cast<std::uintptr_t>(std::strtoull(digits, nullptr, kHexBase));
  const auto site = reinterpret_cast<std::uintptr_t>(g_CallSite);
  return address > site && address - site <= kCallSiteBytes;
}

/**
 * @brief Whether a message starts with the name of a call.
 * @param message A message of the scheduler.
 * @param operation The call's name, such as `kWaitCall`.
 * @return `true` if @p message starts with @p operation followed by `" on"`,
 *         so `"Wait"` does not match `"Wait for a set event"`.
 */
bool NamesCall(const std::string &message, const std::string &operation) {
  return message.compare(0, operation.size() + 3, operation + " on") == 0;
}

/** @brief Which place a check expects a message of the scheduler to name. */
enum class TPlace {
  /// The place of the call after the last `MarkCallSite()`.
  kCallSite,
  /// No place in particular, for the making of a task. On the board GCC makes
  /// `CTask`'s complete object constructor one function with its base object
  /// constructor, so the return address `task.cpp` reads there lies in the
  /// function that called the constructor: the constructor of the class
  /// derived from `CTask`, or the place of the `new` for a plain `CTask`. On
  /// the host the two are separate functions, because Mach-O has no
  /// constructor aliases, and the first calls the second, so the return
  /// address lies in the first.
  kAny,
};

/** @brief A task and the state `ReadState()` found for it. */
struct TFound {
  /// The task to look for; default `nullptr`.
  const CTask *task = nullptr;
  /// The state the scheduler reports for it; default `TaskStateUnknown`,
  /// which stays if the scheduler does not know the task.
  TTaskState state = TaskStateUnknown;
};

/**
 * @brief The callback of `CScheduler::EnumerateTasks()` that reads one
 *        task's state.
 * @param pTask The task the scheduler reports.
 * @param pName Its name; unused.
 * @param State Its state, any `TTaskState`.
 * @param Flags Whether it runs or is suspended; unused.
 * @param pParam The `TFound` to fill.
 * @return `FALSE` to stop once the task is found, `TRUE` to go on.
 */
boolean ReadState(CTask *pTask, [[maybe_unused]] const char *pName, TTaskState State, [[maybe_unused]] TTaskFlags Flags,
                  void *pParam) {
  auto *found = static_cast<TFound *>(pParam);
  if (pTask != found->task) {
    return TRUE;
  }
  found->state = State;
  return FALSE;
}

/**
 * @brief Reads a task's state from the scheduler.
 * @param task The task.
 * @return Its state, or `TaskStateUnknown` if the scheduler does not know it.
 */
TTaskState StateOf(const CTask *task) {
  TFound found{task, TaskStateUnknown};
  static_cast<void>(CScheduler::Get()->EnumerateTasks(ReadState, &found));
  return found.state;
}

/**
 * @brief Runs a call that has to end in a system panic.
 * @param call The call.
 * @return `true` if it threw `TPanic`, `false` if it returned.
 */
template <typename Call>
bool Panics(Call call) {
  try {
    call();
  } catch (const TPanic &) {
    return true;
  }
  return false;
}

/**
 * @brief Ends the program with its failures if a check failed. Each case
 *        starts from the tasks as a case that passed leaves them, and a
 *        scheduler whose tasks are all blocked or asleep never returns from
 *        a yield, because the test's clock stands still.
 */
void StopIfFailed() {
  if (prvsly::test::Failed() == 0) {
    return;
  }
  static_cast<void>(prvsly::test::Finish());
  static_cast<void>(std::fflush(stdout));
  std::_Exit(EXIT_FAILURE);
}

/**
 * @brief Makes the calling thread stand for a core while it lives, and for
 *        core 0 again after it, so the checks around it ask the scheduler as
 *        core 0 does.
 */
class TOnCore {
 public:
  /**
   * @brief Makes the calling thread stand for a core.
   * @param core The core's number, `kTaskCore` for the one the tasks run on.
   */
  explicit TOnCore(unsigned core) { CMultiCoreSupport::SetThisCore(core); }
  /** @brief Makes the calling thread stand for core 0 again. */
  ~TOnCore() { CMultiCoreSupport::SetThisCore(kTaskCore); }
  TOnCore(const TOnCore &) = delete;
  TOnCore &operator=(const TOnCore &) = delete;
};

/**
 * @brief Runs a call as `kSecondaryCore` does.
 * @param call The call.
 */
template <typename Call>
void OnSecondaryCore(Call call) {
  const TOnCore core(kSecondaryCore);
  call();
}

/**
 * @brief The callback of `CScheduler::EnumerateTasks()` that counts the tasks.
 * @param pTask The task the scheduler reports; unused.
 * @param pName Its name; unused.
 * @param State Its state; unused.
 * @param Flags Whether it runs or is suspended; unused.
 * @param pParam The `unsigned` to count in.
 * @return `TRUE`, to go on to the next task.
 */
boolean CountTask([[maybe_unused]] CTask *pTask, [[maybe_unused]] const char *pName, [[maybe_unused]] TTaskState State,
                  [[maybe_unused]] TTaskFlags Flags, void *pParam) {
  ++*static_cast<unsigned *>(pParam);
  return TRUE;
}

/**
 * @brief Counts the tasks the scheduler knows.
 * @return Their number, `2` after `main()` made the second one.
 */
unsigned CountTasks() {
  unsigned tasks = 0;
  static_cast<void>(CScheduler::Get()->EnumerateTasks(CountTask, &tasks));
  return tasks;
}

/**
 * @brief Checks that a call on a secondary core ends in one system panic that
 *        names the call, the core and the place of the call, and ends the
 *        program if it returned, because the call then touched a task of
 *        core 0.
 * @param call The call, which marks its place with `MarkCallSite()` right
 *        before it calls into Circle.
 * @param operation How the panic has to name the call: its message starts
 *        with this.
 * @param name The case, for the check's line.
 * @param what What the check expects, for its line.
 * @param place Which place the panic has to name: `TPlace::kCallSite`, the
 *        default, or `TPlace::kAny`, which checks only the call and the core.
 */
template <typename Call>
void CheckPanics(Call call, const std::string &operation, const char *name, const char *what,
                 TPlace place = TPlace::kCallSite) {
  const unsigned panics = Log().panics;
  bool panicked = false;
  {
    const TOnCore core(kSecondaryCore);
    panicked = Panics(call);
  }
  const TLog log = Log();
  const bool placed = place == TPlace::kAny ? log.panic.find(kSecondaryCoreName) != std::string::npos
                                             : NamesCallSite(log.panic, kSecondaryCoreName);
  prvsly::test::Check(panicked && log.panics == panics + 1 && NamesCall(log.panic, operation) && placed, name, what);
  StopIfFailed();
}

/**
 * @brief Checks that a call on a secondary core returns, is counted once and
 *        is logged once with its name, the core and the place of the call.
 * @param call The call, which marks its place with `MarkCallSite()` right
 *        before it calls into Circle, from a place no earlier call came from.
 * @param operation How the warning has to name the call: its message starts
 *        with this.
 * @param name The case, for the check's line.
 * @param what What the check expects, for its line.
 */
template <typename Call>
void CheckCountedAndLogged(Call call, const std::string &operation, const char *name, const char *what) {
  CScheduler *const scheduler = CScheduler::Get();
  const unsigned calls = scheduler->GetSecondaryCoreCalls();
  const TLog before = Log();
  bool panicked = false;
  {
    const TOnCore core(kSecondaryCore);
    panicked = Panics(call);
  }
  const TLog log = Log();
  const bool named = NamesCall(log.warning, operation) && NamesCallSite(log.warning, kSecondaryCoreName);
  prvsly::test::Check(!panicked && log.panics == before.panics && scheduler->GetSecondaryCoreCalls() == calls + 1 &&
                          log.warnings == before.warnings + 1 && named,
                      name, what);
  StopIfFailed();
}

/**
 * @brief Checks how long a sleep on core 0 keeps its task from running: the
 *        task sleeps, is still asleep one microsecond before its time, and
 *        runs again at its time.
 * @param sleep Puts the current task to sleep.
 * @param microSeconds How long that sleep is, in microseconds, above `0`.
 * @param name The case, for the check's line.
 * @param what What the check expects, for its line.
 */
template <typename Sleep>
void CheckSleepLength(Sleep sleep, unsigned microSeconds, const char *name, const char *what) {
  CScheduler *const scheduler = CScheduler::Get();
  const CTask *const sleeper = scheduler->GetCurrentTask();
  sleep();
  const bool asleep = StateOf(sleeper) == TaskStateSleeping && scheduler->GetCurrentTask() != sleeper;
  CTimer::Advance(microSeconds - 1);
  scheduler->Yield();
  const bool still_asleep = scheduler->GetCurrentTask() != sleeper;
  CTimer::Advance(1);
  scheduler->Yield();
  prvsly::test::Check(asleep && still_asleep && scheduler->GetCurrentTask() == sleeper, name, what);
}

/**
 * @brief Yields from a place of its own, one for each value of @p Place.
 * @tparam Place The place's number, below `kNewPlaces`.
 * @param scheduler The scheduler.
 */
template <unsigned Place>
[[gnu::noinline]] void YieldFromPlace(CScheduler *scheduler) {
  scheduler->Yield();
  g_PlaceYielded[Place] = true;
}

/**
 * @brief Yields from one place, however often and from wherever it is called.
 * @param scheduler The scheduler.
 */
[[gnu::noinline]] void YieldFromOnePlace(CScheduler *scheduler) {
  scheduler->Yield();
  g_OnePlaceYields++;
}

/**
 * @brief Yields from one place that only `TestFirstCallsAtTheSameTime()`
 *        uses, so the scheduler sees that place for the first time there.
 * @param scheduler The scheduler.
 */
[[gnu::noinline]] void YieldFromSharedPlace(CScheduler *scheduler) {
  scheduler->Yield();
  g_SharedPlaceYields++;
}

/**
 * @brief Yields once from each of the places `YieldFromPlace()` has.
 * @param scheduler The scheduler.
 * @param places The places' numbers, `0` to `kNewPlaces - 1`.
 */
template <unsigned... Places>
void YieldFromPlaces(CScheduler *scheduler, [[maybe_unused]] std::integer_sequence<unsigned, Places...> places) {
  (YieldFromPlace<Places>(scheduler), ...);
}

/** @brief On core 0 a yield switches to the other task, and nothing counts as a call from a secondary core. */
void TestCoreZeroSwitchesTasks() {
  constexpr const char *kName = "core 0";
  CMultiCoreSupport::SetThisCore(kTaskCore);
  CScheduler *const scheduler = CScheduler::Get();
  const CTask *const before = scheduler->GetCurrentTask();
  const unsigned switches = g_Switches;
  scheduler->Yield();
  prvsly::test::Check(g_Switches == switches + 1, kName, "a yield switches the task");
  prvsly::test::Check(scheduler->GetCurrentTask() != before, kName, "the other task runs after it");
  prvsly::test::Check(scheduler->GetSecondaryCoreCalls() == 0, kName, "no call counts as one from a secondary core");
  prvsly::test::Check(Log().warnings == 0, kName, "nothing is logged");
}

/**
 * @brief A yield on a secondary core switches nothing and is counted, and
 *        the first one from each place is logged with the place.
 */
void TestSecondaryCoreYield() {
  constexpr const char *kName = "yield on a secondary core";
  CScheduler *const scheduler = CScheduler::Get();
  const CTask *const before = scheduler->GetCurrentTask();
  const unsigned switches = g_Switches;
  CheckCountedAndLogged(
      [scheduler] {
        MarkCallSite();
        scheduler->Yield();
      },
      kYieldCall, kName, "it is counted and logged with the place of the call");
  prvsly::test::Check(g_Switches == switches, kName, "it switches no task");
  prvsly::test::Check(scheduler->GetCurrentTask() == before, kName, "core 0's task stays the current one");
  const unsigned calls = scheduler->GetSecondaryCoreCalls();
  const unsigned warnings = Log().warnings;
  OnSecondaryCore([scheduler] {
    for (unsigned yield = 0; yield < kRepeatedYields; yield++) {
      YieldFromOnePlace(scheduler);
    }
  });
  prvsly::test::Check(scheduler->GetSecondaryCoreCalls() == calls + kRepeatedYields && Log().warnings == warnings + 1,
                      kName, "yields from one place are each counted and logged once");
  {
    const TOnCore core(kOtherSecondaryCore);
    MarkCallSite();
    scheduler->Yield();
  }
  prvsly::test::Check(scheduler->GetSecondaryCoreCalls() == calls + kRepeatedYields + 1 &&
                          Log().warnings == warnings + 2 && NamesCallSite(Log().warning, kOtherSecondaryCoreName),
                      kName, "one from another place on another core is counted and logged with that core");
  prvsly::test::Check(g_Switches == switches, kName, "none of them switches a task");
}

/**
 * @brief A sleep on a secondary core delays that core for its time, is
 *        counted once, is logged once from each place, and leaves core 0's
 *        task awake.
 */
void TestSecondaryCoreSleep() {
  constexpr const char *kName = "sleep on a secondary core";
  CScheduler *const scheduler = CScheduler::Get();
  const CTask *const before = scheduler->GetCurrentTask();
  const unsigned switches = g_Switches;
  const unsigned calls = scheduler->GetSecondaryCoreCalls();
  const unsigned warnings = Log().warnings;
  unsigned long long delayed = CTimer::Delayed();
  OnSecondaryCore([scheduler] {
    MarkCallSite();
    scheduler->usSleep(kSleepMicroSeconds);
  });
  delayed += kSleepMicroSeconds;
  prvsly::test::Check(CTimer::Delayed() == delayed, kName, "usSleep() delays the core for its time");
  // A sleep that did not delay the core put core 0's task to sleep instead.
  StopIfFailed();
  prvsly::test::Check(NamesCall(Log().warning, kMicroSleepCall) && NamesCallSite(Log().warning, kSecondaryCoreName),
                      kName, "usSleep() is logged with its name and the place of the call");
  OnSecondaryCore([scheduler] { scheduler->MsSleep(kSleepMilliSeconds); });
  delayed += kSleepMilliSeconds * kMicroSecondsPerMilliSecond;
  prvsly::test::Check(CTimer::Delayed() == delayed, kName, "MsSleep() delays the core for its time");
  OnSecondaryCore([scheduler] { scheduler->Sleep(kSleepSeconds); });
  delayed += kSleepSeconds * kMicroSecondsPerSecond;
  prvsly::test::Check(CTimer::Delayed() == delayed, kName, "Sleep() delays the core for its time");
  prvsly::test::Check(scheduler->GetSecondaryCoreCalls() == calls + 3, kName, "each sleep is counted");
  OnSecondaryCore([scheduler] { scheduler->Sleep(kLongSleepSeconds); });
  delayed += static_cast<unsigned long long>(kLongSleepSeconds) * kMicroSecondsPerSecond;
  prvsly::test::Check(CTimer::Delayed() == delayed && scheduler->GetSecondaryCoreCalls() == calls + 4, kName,
                      "a Sleep() the scheduler splits delays the core for all of it and is counted once");
  OnSecondaryCore([scheduler] {
    scheduler->usSleep(kNoTime);
    scheduler->MsSleep(kNoTime);
    scheduler->Sleep(kNoTime);
  });
  prvsly::test::Check(CTimer::Delayed() == delayed && scheduler->GetSecondaryCoreCalls() == calls + 7, kName,
                      "a sleep of no time delays nothing and is counted");
  prvsly::test::Check(Log().warnings == warnings + kSleepPlaces, kName, "the sleep from each place is logged once");
  prvsly::test::Check(StateOf(before) == TaskStateReady && scheduler->GetCurrentTask() == before, kName,
                      "core 0's task is not put to sleep");
  prvsly::test::Check(g_Switches == switches, kName, "no task is switched");
}

/**
 * @brief A wait on a secondary core for an event that is clear is a system
 *        panic that names the wait, the core and the place that called
 *        Circle, also through a semaphore, and blocks no task. A wait for an
 *        event that is set returns as on core 0 and is counted.
 */
void TestSecondaryCoreWait() {
  constexpr const char *kName = "wait on a secondary core";
  CScheduler *const scheduler = CScheduler::Get();
  CSynchronizationEvent event;
  CSynchronizationEvent set_event(TRUE);
  CSemaphore semaphore(0);
  const CTask *const before = scheduler->GetCurrentTask();
  const unsigned switches = g_Switches;
  CheckPanics(
      [&event] {
        MarkCallSite();
        event.Wait();
      },
      kWaitCall, kName, "a wait for an event is a panic that names the place of the call");
  CheckPanics(
      [&event] {
        MarkCallSite();
        static_cast<void>(event.WaitWithTimeout(kWaitMicroSeconds));
      },
      kWaitCall, kName, "a wait with a timeout is a panic that names the place of the call");
  CheckPanics(
      [&semaphore] {
        MarkCallSite();
        semaphore.Down();
      },
      kWaitCall, kName, "a wait for a semaphore is a panic that names the caller of the semaphore");
  CheckPanics(
      [&semaphore] {
        MarkCallSite();
        static_cast<void>(semaphore.DownWithTimeout(kWaitMicroSeconds));
      },
      kWaitCall, kName, "a wait for a semaphore with a timeout is a panic that names the caller of the semaphore");
  CheckCountedAndLogged(
      [&set_event] {
        MarkCallSite();
        set_event.Wait();
      },
      kSetEventWaitCall, kName, "a wait for an event that is set returns and is counted and logged");
  bool timed_out = true;
  CheckCountedAndLogged(
      [&set_event, &timed_out] {
        MarkCallSite();
        timed_out = set_event.WaitWithTimeout(kWaitMicroSeconds);
      },
      kSetEventWaitCall, kName, "a wait with a timeout for an event that is set returns and is counted and logged");
  prvsly::test::Check(!timed_out, kName, "a wait with a timeout for an event that is set does not time out");
  prvsly::test::Check(StateOf(before) == TaskStateReady && scheduler->GetCurrentTask() == before, kName,
                      "core 0's task is not blocked");
  prvsly::test::Check(g_Switches == switches, kName, "no task is switched");
}

/**
 * @brief A secondary core has no current task: asking for it, taking a mutex
 *        and making a task there are a system panic that names the place of
 *        the call, and the mutex and the scheduler's tasks stay as they are.
 */
void TestSecondaryCoreHasNoTask() {
  constexpr const char *kName = "no task on a secondary core";
  CScheduler *const scheduler = CScheduler::Get();
  CMutex mutex;
  const unsigned tasks = CountTasks();
  const unsigned switches = g_Switches;
  CheckPanics(
      [scheduler] {
        MarkCallSite();
        static_cast<void>(scheduler->GetCurrentTask());
      },
      kCurrentTaskCall, kName, "asking for the current task is a panic");
  CheckPanics(
      [&mutex] {
        MarkCallSite();
        mutex.Acquire();
      },
      kCurrentTaskCall, kName, "taking a free mutex is a panic that names the caller of the mutex");
  CheckPanics(
      [&mutex] {
        MarkCallSite();
        static_cast<void>(mutex.TryAcquire());
      },
      kCurrentTaskCall, kName, "trying to take a free mutex is a panic that names the caller of the mutex");
  CheckPanics(
      [] { static_cast<void>(new CTask(TASK_STACK_SIZE)); },
      kNewTaskCall, kName, "making a task is a panic", TPlace::kAny);
  prvsly::test::Check(CountTasks() == tasks, kName, "the scheduler knows no further task");
  prvsly::test::Check(g_Switches == switches, kName, "no task is switched");
  // A mutex a secondary core had taken would belong to core 0's task, and
  // that task could take it a second time. It is free, so the other task of
  // core 0 takes it.
  scheduler->Yield();
  const bool free_mutex = mutex.TryAcquire();
  prvsly::test::Check(free_mutex, kName, "the mutex stays free");
  if (free_mutex) {
    mutex.Release();
  }
}

/**
 * @brief Releasing a mutex on a secondary core is a system panic that names
 *        the caller of the mutex, in every build, and core 0's task keeps the
 *        mutex until it releases it itself.
 */
void TestSecondaryCoreRelease() {
  constexpr const char *kName = "mutex released on a secondary core";
  CScheduler *const scheduler = CScheduler::Get();
  CMutex mutex;
  const CTask *const owner = scheduler->GetCurrentTask();
  mutex.Acquire();
  CheckPanics(
      [&mutex] {
        MarkCallSite();
        mutex.Release();
      },
      kCurrentTaskCall, kName, "releasing a mutex is a panic that names the caller of the mutex");
  // The release on core 0 frees the mutex and yields, so the other task of
  // core 0 runs after it and finds the mutex free. Had the secondary core
  // released it, this release would not free it.
  mutex.Release();
  const bool switched = scheduler->GetCurrentTask() != owner;
  const bool free_mutex = mutex.TryAcquire();
  prvsly::test::Check(switched && free_mutex, kName, "core 0's task held it until it released it itself");
  if (free_mutex) {
    mutex.Release();
  }
}

/**
 * @brief Ending a task on a secondary core is a system panic that names the
 *        place of the call and leaves the task as it is, and waiting there
 *        for the end of a task is a panic that names the place of the call
 *        before it reads the task list, which core 0 may change meanwhile.
 */
void TestSecondaryCoreTaskEnd() {
  constexpr const char *kName = "task ended on a secondary core";
  // Created suspended, it never runs, so it neither ends nor joins the
  // other tasks' turns.
  CTask *const task = new CTask(TASK_STACK_SIZE, TRUE);
  const unsigned switches = g_Switches;
  CheckPanics(
      [task] {
        MarkCallSite();
        task->Terminate();
      },
      kTerminateCall, kName, "ending a task is a panic that names the place of the call");
  prvsly::test::Check(StateOf(task) == TaskStateNew, kName, "the task is not ended");
  CheckPanics(
      [task] {
        MarkCallSite();
        task->WaitForTermination();
      },
      kWaitForTerminationCall, kName, "waiting for the end of a task is a panic that names the place of the call");
  prvsly::test::Check(g_Switches == switches, kName, "no task is switched");
}

/**
 * @brief On core 0 each sleep keeps its task asleep for its time, a wait
 *        blocks its task until the event is set, and a wait for an event
 *        that is set returns at once.
 */
void TestCoreZeroSleepsAndWaits() {
  constexpr const char *kName = "core 0 sleeps and waits";
  CMultiCoreSupport::SetThisCore(kTaskCore);
  CScheduler *const scheduler = CScheduler::Get();
  const unsigned calls = scheduler->GetSecondaryCoreCalls();
  const unsigned warnings = Log().warnings;
  CheckSleepLength([scheduler] { scheduler->usSleep(kSleepMicroSeconds); }, kSleepMicroSeconds, kName,
                   "usSleep() keeps its task asleep for its time");
  CheckSleepLength([scheduler] { scheduler->MsSleep(kSleepMilliSeconds); },
                   kSleepMilliSeconds * kMicroSecondsPerMilliSecond, kName, "MsSleep() keeps its task asleep for its time");
  CheckSleepLength([scheduler] { scheduler->Sleep(kSleepSeconds); }, kSleepSeconds * kMicroSecondsPerSecond, kName,
                   "Sleep() keeps its task asleep for its time");

  CSynchronizationEvent event;
  const CTask *const waiter = scheduler->GetCurrentTask();
  event.Wait();
  const bool blocked = StateOf(waiter) == TaskStateBlocked && scheduler->GetCurrentTask() != waiter;
  event.Set();
  prvsly::test::Check(blocked && StateOf(waiter) == TaskStateReady, kName, "a wait blocks its task until the event is set");
  const CTask *const current = scheduler->GetCurrentTask();
  const unsigned switches = g_Switches;
  event.Wait();
  prvsly::test::Check(g_Switches == switches && scheduler->GetCurrentTask() == current, kName,
                      "a wait for an event that is set returns at once");
  prvsly::test::Check(scheduler->GetSecondaryCoreCalls() == calls && Log().warnings == warnings, kName,
                      "none of it counts as a call from a secondary core");
}

/**
 * @brief Core 0 and two secondary cores yield at the same time: only core 0's
 *        yields switch a task, every yield of the others is counted, and the
 *        place the two cores share is logged once. ThreadSanitizer reports a
 *        secondary core that touches a task.
 */
void TestCoresYieldAtTheSameTime() {
  constexpr const char *kName = "three cores at the same time";
  CScheduler *const scheduler = CScheduler::Get();
  const unsigned switches = g_Switches;
  const unsigned calls = scheduler->GetSecondaryCoreCalls();
  const unsigned warnings = Log().warnings;
  const auto yield_on = [scheduler](unsigned core) {
    CMultiCoreSupport::SetThisCore(core);
    for (unsigned yield = 0; yield < kYieldsPerCore; yield++) {
      scheduler->Yield();
    }
  };
  std::thread first(yield_on, kSecondaryCore);
  std::thread second(yield_on, kOtherSecondaryCore);
  yield_on(kTaskCore);
  first.join();
  second.join();
  prvsly::test::Check(g_Switches == switches + kYieldsPerCore, kName, "only core 0's yields switch a task");
  prvsly::test::Check(scheduler->GetSecondaryCoreCalls() == calls + kYieldingSecondaryCores * kYieldsPerCore, kName,
                      "every yield of the two secondary cores is counted");
  prvsly::test::Check(Log().warnings == warnings + 1, kName, "the place both cores yield from is logged once");
}

/**
 * @brief Two secondary cores make their first call from one place at the
 *        same time: it is counted twice and logged once. The two threads
 *        leave a latch together and make that one call each, so nothing but
 *        the scheduler's own lock orders their reads and writes of the
 *        logged places, and ThreadSanitizer reports them without it.
 */
void TestFirstCallsAtTheSameTime() {
  constexpr const char *kName = "first calls at the same time";
  CScheduler *const scheduler = CScheduler::Get();
  const unsigned calls = scheduler->GetSecondaryCoreCalls();
  const unsigned warnings = Log().warnings;
  std::latch start(kYieldingSecondaryCores);
  const auto yield_on = [scheduler, &start](unsigned core) {
    CMultiCoreSupport::SetThisCore(core);
    start.arrive_and_wait();
    YieldFromSharedPlace(scheduler);
  };
  std::thread first(yield_on, kSecondaryCore);
  std::thread second(yield_on, kOtherSecondaryCore);
  first.join();
  second.join();
  prvsly::test::Check(scheduler->GetSecondaryCoreCalls() == calls + kYieldingSecondaryCores, kName,
                      "both calls are counted");
  prvsly::test::Check(Log().warnings == warnings + 1, kName, "the place is logged once");
}

/**
 * @brief The scheduler logs the first call from `MAX_SECONDARY_CORE_CALLERS`
 *        places and counts the calls from further places without a line.
 */
void TestCallersBeyondTheLimit() {
  constexpr const char *kName = "places beyond the limit";
  CScheduler *const scheduler = CScheduler::Get();
  const unsigned calls = scheduler->GetSecondaryCoreCalls();
  const unsigned warnings = Log().warnings;
  prvsly::test::Check(warnings < kLoggedPlaces, kName, "the cases before logged fewer places than that");
  StopIfFailed();
  OnSecondaryCore([scheduler] { YieldFromPlaces(scheduler, std::make_integer_sequence<unsigned, kNewPlaces>{}); });
  prvsly::test::Check(scheduler->GetSecondaryCoreCalls() == calls + kNewPlaces, kName, "every call is counted");
  prvsly::test::Check(Log().warnings == kLoggedPlaces, kName, "the places are logged until kLoggedPlaces of them are");
}

}  // namespace

/**
 * @brief Takes a task's stack from the host's heap, for the stack of a task
 *        created with the checked constructor, which no case here uses.
 * @param size The bytes to allocate.
 * @param type The heap; unused, the host has one.
 * @return The block; `0` if the host has no memory left.
 */
void *CMemorySystem::HeapAllocate(size_t size, [[maybe_unused]] int type) {
  return std::malloc(size);  // NOLINT(cppcoreguidelines-no-malloc): pairs with HeapFree()
}

/**
 * @brief Gives back a block from `HeapAllocate()`.
 * @param block The block.
 */
void CMemorySystem::HeapFree(void *block) {
  std::free(block);  // NOLINT(cppcoreguidelines-no-malloc): see HeapAllocate()
}

/**
 * @brief Stands in for Circle's task switch, an assembly routine that saves
 *        one task's registers and loads another's. Here it counts the switch
 *        and returns, so the caller goes on as the task the scheduler chose.
 * @param pOldRegs Where the task that stops keeps its registers; unused.
 * @param pNewRegs The registers of the task that goes on; unused.
 */
extern "C" void TaskSwitch([[maybe_unused]] TTaskRegisters *pOldRegs, [[maybe_unused]] TTaskRegisters *pNewRegs) {
  g_Switches++;
}

/**
 * @brief Stands in for Circle's start-up code, which tells
 *        `GetCurrentStack()` in `lib/sched/scheduler.cpp` where the calling
 *        core's stack is. Nothing in the test asks for it.
 * @return A stack of size `0` at address `0`.
 */
extern "C" TStackInfo __GetCurrentStackNoWeak() { return {0, 0}; }

/**
 * @brief Makes the scheduler with its main task and a second task, then runs
 *        the cases one after the other.
 * @return `0` if every check held, `1` otherwise.
 */
int main() {
  CLogger::Get()->SetSink(TakeMessage);
  static CScheduler scheduler;
  // The scheduler keeps the task in its table and frees it when it ends.
  static const CTask *const second_task = new CTask(TASK_STACK_SIZE);
  static_cast<void>(second_task);
  TestCoreZeroSwitchesTasks();
  StopIfFailed();
  TestSecondaryCoreYield();
  StopIfFailed();
  TestSecondaryCoreSleep();
  StopIfFailed();
  TestSecondaryCoreWait();
  StopIfFailed();
  TestSecondaryCoreHasNoTask();
  StopIfFailed();
  TestSecondaryCoreRelease();
  StopIfFailed();
  TestSecondaryCoreTaskEnd();
  StopIfFailed();
  TestCoreZeroSleepsAndWaits();
  StopIfFailed();
  TestCoresYieldAtTheSameTime();
  StopIfFailed();
  TestFirstCallsAtTheSameTime();
  StopIfFailed();
  TestCallersBeyondTheLimit();
  return prvsly::test::Finish();
}
