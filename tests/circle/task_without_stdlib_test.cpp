//
// task_without_stdlib_test.cpp
//
// Tests Circle's CTask constructors as Circle builds them where an
// application uses no C++ standard library (STDLIB_SUPPORT 1, Circle's
// default). The module's rule compiles the real lib/sched/task.cpp without
// the library's headers (-nostdinc++). This test is the heap both
// constructors take a stack from, and the logger of
// tests/circle/task_stubs/ keeps what task.cpp logs. Both constructors ask
// the heap with may_fail, so that a full heap returns 0 without taking its
// reserve. For the checked constructor a heap that fails leaves the task
// invalid, outside the scheduler and without a message. For the other one a
// stack the heap cannot give is a panic that names the caller. A stack
// the heap gave is given back once the task ends, and a task made suspended
// stays new through either constructor.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/logger.h>
#include <circle/memory.h>
#include <circle/sched/scheduler.h>
#include <circle/sched/task.h>

#include <cstdlib>
#include <cstring>

#include "core/testing/check.hpp"

namespace {

/// @brief Whether the heap fails: `false` at the start, `true` while a test makes it fail.
bool s_bHeapFails = false;

/// @brief Whether the last request to the heap handles `0` (`may_fail`); `FALSE` at the start.
boolean s_bLastMayFail = FALSE;

/// @brief The blocks the heap has given, `0` at the start.
unsigned s_nAllocated = 0;

/// @brief The blocks given back to the heap, `0` at the start.
unsigned s_nFreed = 0;

/// @brief The runs of every task this test made, `0` at the start.
unsigned s_nRuns = 0;

}  // namespace

/**
 * @brief The heap every task's stack comes from.
 * @param size The bytes to allocate.
 * @param type The heap, which the test does not tell apart.
 * @param may_fail Whether the caller handles `0`, which the test keeps in `s_bLastMayFail`.
 * @return The block; `0` while `s_bHeapFails` is `true`.
 */
void *CMemorySystem::HeapAllocate(size_t size, [[maybe_unused]] int type, boolean may_fail) {
  s_bLastMayFail = may_fail;
  if (s_bHeapFails) {
    return nullptr;
  }
  ++s_nAllocated;
  return std::malloc(size);  // NOLINT(cppcoreguidelines-no-malloc): the heap gives raw blocks, as Circle's does
}

/**
 * @brief Gives back a block from `HeapAllocate()`.
 * @param block The block.
 */
void CMemorySystem::HeapFree(void *block) {
  ++s_nFreed;
  std::free(block);  // NOLINT(cppcoreguidelines-no-malloc): see HeapAllocate()
}

namespace {

using prvsly::test::Check;

/// @brief The name every check of this test prints.
constexpr const char *kName = "Circle task without the C++ standard library";

/// @brief The start of the panic for a stack the heap cannot give, which goes on with the caller's address.
constexpr const char *kNoStack = "No stack for new task (caller 0x";

/** @brief A task whose stack the checked constructor allocates. */
class CheckedTask : public CTask {
public:
  /**
   * @brief Takes its stack from the heap, and joins the scheduler only with one.
   * @param suspended `TRUE` for a task that does not run before `Start()`, `FALSE` by default.
   */
  explicit CheckedTask(boolean suspended = FALSE) : CTask(TASK_STACK_SIZE, suspended, TaskCreationChecked) {}

  /** @brief Counts the run. */
  void Run() override { ++s_nRuns; }
};

/** @brief A task whose stack the constructor without a check allocates. */
class PlainTask : public CTask {
public:
  /**
   * @brief Takes its stack from the heap, and reports a missing one with a panic.
   * @param suspended `TRUE` for a task that does not run before `Start()`, `FALSE` by default.
   */
  explicit PlainTask(boolean suspended = FALSE) : CTask(TASK_STACK_SIZE, suspended) {}

  /** @brief Counts the run. */
  void Run() override { ++s_nRuns; }
};

/** @brief A heap that fails leaves a checked task invalid and outside the scheduler, without a message. */
void TestHeapFailure() {
  const unsigned runs = s_nRuns;
  const unsigned freed = s_nFreed;
  const unsigned panics = CLogger::Get()->Panics();
  s_bHeapFails = true;
  CheckedTask *task = new CheckedTask;
  Check(s_bLastMayFail == TRUE, kName, "the checked constructor asks the heap to return 0 rather than take its reserve");
  Check(!task->IsValid() && CScheduler::StateOf(*task) == TaskStateUnknown, kName,
        "a stack the heap cannot give leaves the task invalid");
  Check(CScheduler::Get()->Registered() == nullptr, kName, "and the invalid task stays outside the scheduler");
  Check(CLogger::Get()->Panics() == panics, kName, "and nothing halts the system");
  delete task;
  Check(s_nRuns == runs && s_nFreed == freed, kName, "and deleting it runs nothing and gives nothing back");
  s_bHeapFails = false;
}

/** @brief A stack the heap gave makes a valid task, whose end gives the stack back. */
void TestCheckedStack() {
  const unsigned runs = s_nRuns;
  const unsigned allocated = s_nAllocated;
  const unsigned freed = s_nFreed;
  CheckedTask *task = new CheckedTask;
  Check(task->IsValid() && s_nAllocated == allocated + 1, kName, "a stack from the heap makes a valid task");
  Check(CScheduler::Get()->Registered() == task && CScheduler::StateOf(*task) == TaskStateReady, kName,
        "and the valid task joins the scheduler ready to run");
  CScheduler::Get()->RunNext();
  Check(s_nRuns == runs + 1 && s_nFreed == freed + 1, kName,
        "the task runs once, and its end gives the stack back to the heap once");
}

/** @brief The constructor without a check takes its stack from the heap as well, and gives it back there. */
void TestPlainStack() {
  const unsigned runs = s_nRuns;
  const unsigned allocated = s_nAllocated;
  const unsigned freed = s_nFreed;
  PlainTask *task = new PlainTask;
  Check(task->IsValid() && CScheduler::Get()->Registered() == task && CScheduler::StateOf(*task) == TaskStateReady,
        kName, "a task without the check joins the scheduler ready to run");
  Check(s_nAllocated == allocated + 1 && s_bLastMayFail == TRUE, kName,
        "and its stack comes from the heap, asked to return 0 rather than take its reserve");
  CScheduler::Get()->RunNext();
  Check(s_nRuns == runs + 1 && s_nFreed == freed + 1, kName, "its end gives the stack back to the heap once");
}

/** @brief A stack the heap cannot give to a task without the check is a panic, which names the caller. */
void TestPlainFailure() {
  const unsigned freed = s_nFreed;
  const unsigned panics = CLogger::Get()->Panics();
  s_bHeapFails = true;
  PlainTask *task = new PlainTask;
  Check(CLogger::Get()->Panics() == panics + 1 && std::strncmp(CLogger::Get()->Last(), kNoStack, std::strlen(kNoStack)) == 0,
        kName,
        "a stack the heap cannot give is a panic that names the caller");
  Check(!task->IsValid() && CScheduler::Get()->Registered() == nullptr, kName,
        "and where the system went on, the task would stay outside the scheduler");
  delete task;
  Check(s_nFreed == freed, kName, "and deleting it gives nothing back");
  s_bHeapFails = false;
}

/** @brief A task made suspended stays new through either constructor until it starts. */
void TestSuspendedCreation() {
  CheckedTask *checked = new CheckedTask(TRUE);
  Check(CScheduler::StateOf(*checked) == TaskStateNew, kName, "a checked task made suspended is new");
  CScheduler::Get()->RunNext();
  PlainTask *plain = new PlainTask(TRUE);
  Check(CScheduler::StateOf(*plain) == TaskStateNew, kName, "a task without the check made suspended is new");
  CScheduler::Get()->RunNext();
}

}  // namespace

int main() {
  TestHeapFailure();
  TestCheckedStack();
  TestPlainStack();
  TestPlainFailure();
  TestSuspendedCreation();
  return prvsly::test::Finish();
}
