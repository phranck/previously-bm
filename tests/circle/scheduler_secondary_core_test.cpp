/**
 * @file scheduler_secondary_core_test.cpp
 * @brief Checks that Circle's scheduler switches tasks for core 0 alone: a
 *        yield or a sleep on a secondary core leaves the tasks as they are
 *        and is counted, and a wait, a question for the current task and a
 *        new task there stop the system.
 *
 * The test builds Circle's real `lib/sched/scheduler.cpp`,
 * `synchronizationevent.cpp`, `mutex.cpp` and `semaphore.cpp`, and runs them
 * under ThreadSanitizer. Each thread says which core it stands for
 * (`tests/circle/sched_stubs/circle/multicore.h`), so the scheduler's own
 * question, which core a call runs on, gets the answer the test chose.
 *
 * `CTask` is Circle's class (`include/circle/sched/task.h`) with this file's
 * methods, because Circle's `lib/sched/task.cpp` sets a task's registers up
 * with Arm instructions. `TaskSwitch()`, Circle's assembly routine, is this
 * file's too: it counts the switch and returns, so the caller goes on as the
 * task the scheduler chose. A `LogPanic` message, which halts every core on
 * the board, throws `TPanic` here, so a call that has to panic never goes on.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"

#include <circle/logger.h>
#include <circle/multicore.h>
#include <circle/sched/mutex.h>
#include <circle/sched/scheduler.h>
#include <circle/sched/semaphore.h>
#include <circle/sched/synchronizationevent.h>
#include <circle/sched/task.h>
#include <circle/timer.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <string>
#include <thread>

namespace {

/// The core Circle's tasks run on: `0`.
constexpr unsigned kTaskCore = 0;
/// A secondary core: `1`, the first of them.
constexpr unsigned kSecondaryCore = 1;
/// Another secondary core: `2`.
constexpr unsigned kOtherSecondaryCore = 2;
/// How the scheduler's messages name `kSecondaryCore`: `"core 1"`.
constexpr const char *kSecondaryCoreName = "core 1";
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
/// How the scheduler's panic names a wait: `"Wait"`.
constexpr const char *kWaitCall = "Wait";
/// How the scheduler's panic names the question for the current task:
/// `"GetCurrentTask"`.
constexpr const char *kCurrentTaskCall = "GetCurrentTask";
/// How the scheduler's panic names the making of a task: `"New task"`.
constexpr const char *kNewTaskCall = "New task";
/// The timeout of the test's wait with one, in microseconds: `1000`.
constexpr unsigned kWaitMicroSeconds = 1000;
/// How many times each core yields while the others do: `20000`, enough for
/// the three threads to overlap under ThreadSanitizer.
constexpr unsigned kYieldsPerCore = 20000;
/// The cores that yield at the same time as core 0 in that case: `2`.
constexpr unsigned kYieldingSecondaryCores = 2;

/// How many times `TaskSwitch()` ran since the program's start; `0` then.
std::atomic<unsigned> g_Switches{0};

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
 * @brief Whether a message names the secondary core the test called from.
 * @param message A message of the scheduler.
 * @return `true` if it holds `kSecondaryCoreName`.
 */
bool NamesSecondaryCore(const std::string &message) { return message.find(kSecondaryCoreName) != std::string::npos; }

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
 *        names the call and the core, and ends the program if it returned,
 *        because the call then touched a task of core 0.
 * @param call The call.
 * @param operation How the panic has to name the call: its message starts
 *        with this.
 * @param name The case, for the check's line.
 * @param what What the check expects, for its line.
 */
template <typename Call>
void CheckPanics(Call call, const std::string &operation, const char *name, const char *what) {
  const unsigned panics = Log().panics;
  bool panicked = false;
  {
    const TOnCore core(kSecondaryCore);
    panicked = Panics(call);
  }
  const TLog log = Log();
  const bool named = log.panic.compare(0, operation.size(), operation) == 0 && NamesSecondaryCore(log.panic);
  prvsly::test::Check(panicked && log.panics == panics + 1 && named, name, what);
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
}

/** @brief A yield on a secondary core switches nothing, is counted, and the first one is logged. */
void TestSecondaryCoreYield() {
  constexpr const char *kName = "yield on a secondary core";
  CScheduler *const scheduler = CScheduler::Get();
  const CTask *const before = scheduler->GetCurrentTask();
  const unsigned switches = g_Switches;
  OnSecondaryCore([scheduler] { scheduler->Yield(); });
  prvsly::test::Check(g_Switches == switches, kName, "it switches no task");
  prvsly::test::Check(scheduler->GetCurrentTask() == before, kName, "core 0's task stays the current one");
  prvsly::test::Check(scheduler->GetSecondaryCoreCalls() == 1, kName, "it is counted");
  prvsly::test::Check(Log().warnings == 1 && NamesSecondaryCore(Log().warning), kName,
                      "the first one is logged with its core");
  {
    const TOnCore core(kOtherSecondaryCore);
    scheduler->Yield();
  }
  prvsly::test::Check(scheduler->GetSecondaryCoreCalls() == 2, kName, "one from another core is counted too");
  prvsly::test::Check(Log().warnings == 1, kName, "only the first one is logged");
}

/** @brief A sleep on a secondary core delays that core for its time, is counted once, and leaves core 0's task awake. */
void TestSecondaryCoreSleep() {
  constexpr const char *kName = "sleep on a secondary core";
  CScheduler *const scheduler = CScheduler::Get();
  const CTask *const before = scheduler->GetCurrentTask();
  const unsigned switches = g_Switches;
  const unsigned calls = scheduler->GetSecondaryCoreCalls();
  unsigned long long delayed = CTimer::Delayed();
  OnSecondaryCore([scheduler] { scheduler->usSleep(kSleepMicroSeconds); });
  delayed += kSleepMicroSeconds;
  prvsly::test::Check(CTimer::Delayed() == delayed, kName, "usSleep() delays the core for its time");
  // A sleep that did not delay the core put core 0's task to sleep instead.
  StopIfFailed();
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
  prvsly::test::Check(StateOf(before) == TaskStateReady && scheduler->GetCurrentTask() == before, kName,
                      "core 0's task is not put to sleep");
  prvsly::test::Check(g_Switches == switches, kName, "no task is switched");
}

/** @brief A wait on a secondary core is a system panic that names the wait and the core, and blocks no task. */
void TestSecondaryCoreWait() {
  constexpr const char *kName = "wait on a secondary core";
  CScheduler *const scheduler = CScheduler::Get();
  CSynchronizationEvent event;
  CSynchronizationEvent set_event(TRUE);
  CSemaphore semaphore(0);
  const CTask *const before = scheduler->GetCurrentTask();
  const unsigned switches = g_Switches;
  CheckPanics([&event] { event.Wait(); }, kWaitCall, kName, "a wait for an event is a panic");
  CheckPanics([&event] { static_cast<void>(event.WaitWithTimeout(kWaitMicroSeconds)); }, kWaitCall, kName,
              "a wait with a timeout is a panic");
  CheckPanics([&set_event] { set_event.Wait(); }, kWaitCall, kName, "a wait for an event that is set is a panic");
  CheckPanics([&semaphore] { semaphore.Down(); }, kWaitCall, kName, "a wait for a semaphore is a panic");
  prvsly::test::Check(StateOf(before) == TaskStateReady && scheduler->GetCurrentTask() == before, kName,
                      "core 0's task is not blocked");
  prvsly::test::Check(g_Switches == switches, kName, "no task is switched");
}

/**
 * @brief A secondary core has no current task: asking for it, taking a mutex
 *        and making a task there are a system panic, and the mutex and the
 *        scheduler's tasks stay as they are.
 */
void TestSecondaryCoreHasNoTask() {
  constexpr const char *kName = "no task on a secondary core";
  CScheduler *const scheduler = CScheduler::Get();
  CMutex mutex;
  const unsigned tasks = CountTasks();
  const unsigned switches = g_Switches;
  CheckPanics([scheduler] { static_cast<void>(scheduler->GetCurrentTask()); }, kCurrentTaskCall, kName,
              "asking for the current task is a panic");
  CheckPanics([&mutex] { mutex.Acquire(); }, kCurrentTaskCall, kName, "taking a free mutex is a panic");
  CheckPanics([&mutex] { static_cast<void>(mutex.TryAcquire()); }, kCurrentTaskCall, kName,
              "trying to take a free mutex is a panic");
  CheckPanics([] { static_cast<void>(new CTask(TASK_STACK_SIZE)); }, kNewTaskCall, kName, "making a task is a panic");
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

/** @brief On core 0 each sleep keeps its task asleep for its time, and a wait blocks its task until the event is set. */
void TestCoreZeroSleepsAndWaits() {
  constexpr const char *kName = "core 0 sleeps and waits";
  CMultiCoreSupport::SetThisCore(kTaskCore);
  CScheduler *const scheduler = CScheduler::Get();
  const unsigned calls = scheduler->GetSecondaryCoreCalls();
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
  prvsly::test::Check(scheduler->GetSecondaryCoreCalls() == calls, kName, "none of it counts as a call from a secondary core");
}

/**
 * @brief Core 0 and two secondary cores yield at the same time: only core 0's
 *        yields switch a task, and every yield of the others is counted.
 *        ThreadSanitizer reports a secondary core that touches a task.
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
  prvsly::test::Check(Log().warnings == warnings, kName, "none of them is logged again");
}

}  // namespace

/**
 * @brief Makes a task as Circle does, without a stack: ready or new, and
 *        known to the scheduler. The test switches no registers, so no task
 *        needs a stack of its own.
 * @param nStackSize The stack size Circle would allocate, `0` for the main
 *        task; kept and not allocated.
 * @param bCreateSuspended `TRUE` for a task that starts in `TaskStateNew`,
 *        `FALSE` for one that is ready.
 */
CTask::CTask(unsigned nStackSize, boolean bCreateSuspended)
    : m_State(bCreateSuspended ? TaskStateNew : TaskStateReady),
      m_bSuspended(FALSE),
      m_nWakeTicks(0),
      m_Regs{},
      m_nStackSize(nStackSize),
      m_pStack(nullptr),
      m_pUserData{},
      m_pWaitListNext(nullptr) {
  CScheduler::Get()->AddTask(this, __builtin_return_address(0));
}

/** @brief Ends a task, which has no stack to free here. */
CTask::~CTask() = default;

/** @brief A task's work, which no test task has: the test switches no registers, so nothing calls it. */
void CTask::Run() {}

/** @brief Starts a task as Circle does: a new one becomes ready, a suspended one runs again. */
void CTask::Start() {
  if (m_State == TaskStateNew) {
    m_State = TaskStateReady;
  } else {
    m_bSuspended = FALSE;
  }
}

/**
 * @brief Names a task, as Circle does.
 * @param pName The name, which the scheduler gives its main task.
 */
void CTask::SetName(const char *pName) { m_Name = pName; }

/**
 * @brief Reads a task's name, as Circle does.
 * @return The name `SetName()` gave it, empty for a task that has none.
 */
const char *CTask::GetName() const { return m_Name; }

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
  TestCoreZeroSleepsAndWaits();
  StopIfFailed();
  TestCoresYieldAtTheSameTime();
  return prvsly::test::Finish();
}
