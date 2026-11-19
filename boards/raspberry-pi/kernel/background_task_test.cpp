/**
 * @file background_task_test.cpp
 * @brief Tests checked creation and normal completion of emulator background tasks.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/allocation_failure.hpp"
#include "core/concurrency/core_task.hpp"
#include "core/testing/check.hpp"
#include "host/system.h"

#include <circle/logger.h>
#include <circle/memory.h>
#include <circle/sched/scheduler.h>

#include <new>

/**
 * @brief The heap every task's stack comes from: the global allocation,
 *        which `SetAllocationFailureAfter()` makes fail.
 * @param size The bytes to allocate.
 * @param type The heap, which the test does not tell apart.
 * @param may_fail Whether the caller handles `nullptr`, which the test does not tell apart.
 * @return The block; `nullptr` once the allocation fails.
 */
void *CMemorySystem::HeapAllocate(size_t size, [[maybe_unused]] int type, [[maybe_unused]] boolean may_fail) {
  return ::operator new(size, std::nothrow);
}

/**
 * @brief Gives back a block from `HeapAllocate()`.
 * @param block The block.
 */
void CMemorySystem::HeapFree(void *block) { ::operator delete(block); }

namespace {

using prvsly::test::Check;
using prvsly::test::SetAllocationFailure;
using prvsly::test::SetAllocationFailureAfter;

constexpr const char *kName = "background task";
unsigned s_Core0Calls = 0;

/**
 * @brief Counts a callback invocation.
 * @param argument A pointer to the invocation count.
 */
void CountRun(void *argument) {
  auto *runs = static_cast<unsigned *>(argument);
  ++*runs;
}

/** @brief Fails the outer task allocation before any constructor runs. */
void TestOuterAllocationFailure() {
  unsigned runs = 0;
  SetAllocationFailureAfter(0);
  Check(prvsly_run_in_background(CountRun, &runs) == 0, kName, "an outer allocation failure returns zero");
  Check(runs == 0 && CScheduler::Get()->Registered() == nullptr, kName, "and no partial task runs or registers");
  SetAllocationFailure(false);
}

/** @brief Fails the stack allocation after the outer task exists. */
void TestStackAllocationFailure() {
  unsigned runs = 0;
  const unsigned panics = CLogger::Get()->Panics();
  SetAllocationFailureAfter(1);
  Check(prvsly_run_in_background(CountRun, &runs) == 0, kName, "a stack allocation failure returns zero");
  Check(runs == 0 && CScheduler::Get()->Registered() == nullptr, kName, "and the failed task neither runs nor remains registered");
  Check(CLogger::Get()->Panics() == panics, kName, "and nothing halts the system");
  SetAllocationFailure(false);
}

/** @brief Runs a successful task once and lets the scheduler delete it. */
void TestSuccessfulTask() {
  unsigned runs = 0;
  SetAllocationFailure(false);
  const unsigned core0_before = s_Core0Calls;
  Check(prvsly_run_in_background(CountRun, &runs) == 1 && s_Core0Calls == core0_before + 1, kName,
        "a task with an object and a stack is accepted through the core 0 owner");
  CScheduler *scheduler = CScheduler::Get();
  CTask *task = scheduler->Registered();
  Check(task != nullptr && scheduler->IsValidTask(task), kName, "and is owned by the scheduler before it runs");
  scheduler->RunNext();
  Check(runs == 1 && scheduler->Registered() == nullptr, kName, "the function runs once and the terminated task is deleted normally");
}

}  // namespace

namespace prvsly {
void RunOnCore0(CoreTask::Function function, void *context) {
  ++s_Core0Calls;
  function(context);
}
}  // namespace prvsly

int main() {
  TestOuterAllocationFailure();
  TestStackAllocationFailure();
  TestSuccessfulTask();
  return prvsly::test::Finish();
}
