//
// task_without_stdlib_test.cpp
//
// Tests Circle's CTask constructors as Circle builds them where an
// application uses no C++ standard library (STDLIB_SUPPORT 1, Circle's
// default). The module's rule compiles the real lib/sched/task.cpp without
// the library's headers (-nostdinc++). This test is the heap the checked
// constructor takes a stack from: a heap that fails leaves the task invalid
// and outside the scheduler, and a stack it gave is given back once the task
// ends. It also counts the stacks of the constructor without the check,
// which come from new [] and go back with delete [], and it reads whether a
// task made suspended stays new through either constructor.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/memory.h>
#include <circle/sched/scheduler.h>
#include <circle/sched/task.h>

#include <cstddef>
#include <cstdlib>
#include <new>

#include "core/testing/check.hpp"

namespace {

/// @brief Whether the heap fails: `false` at the start, `true` while a test makes it fail.
bool s_bHeapFails = false;

/// @brief The blocks the heap has given, `0` at the start.
unsigned s_nAllocated = 0;

/// @brief The blocks given back to the heap, `0` at the start.
unsigned s_nFreed = 0;

/// @brief The block the last `new []` of `TASK_STACK_SIZE` bytes returned,
///        which is the stack of a task made without the check; `nullptr` at
///        the start and once that block is freed.
void *s_pPlainStack = nullptr;

/// @brief The `new []` of `TASK_STACK_SIZE` bytes so far, `0` at the start.
unsigned s_nPlainAllocated = 0;

/// @brief The `delete []` of a block from `s_pPlainStack` so far, `0` at the start.
unsigned s_nPlainFreed = 0;

/// @brief The runs of every task this test made, `0` at the start.
unsigned s_nRuns = 0;

}  // namespace

/**
 * @brief The heap a checked task's stack comes from.
 * @param size The bytes to allocate.
 * @param type The heap, which the test does not tell apart.
 * @return The block; `0` while `s_bHeapFails` is `true`.
 */
void *CMemorySystem::HeapAllocate(size_t size, [[maybe_unused]] int type) {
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

/**
 * @brief Every `new []` of the program, which counts a block of `TASK_STACK_SIZE` bytes.
 * @param size The bytes to allocate.
 * @return The block.
 * @throws `std::bad_alloc` where `std::malloc` returns `nullptr`.
 */
void *operator new[](std::size_t size) {
  void *block = std::malloc(size == 0 ? 1 : size);  // NOLINT(cppcoreguidelines-no-malloc): the replacement allocates raw bytes
  if (block == nullptr) {
    throw std::bad_alloc{};
  }
  if (size == TASK_STACK_SIZE) {
    s_pPlainStack = block;
    ++s_nPlainAllocated;
  }
  return block;
}

/**
 * @brief Every `delete []` of the program, which counts the block `s_pPlainStack` names.
 * @param block The block, or `nullptr`.
 */
void operator delete[](void *block) noexcept {
  if (block != nullptr && block == s_pPlainStack) {
    s_pPlainStack = nullptr;
    ++s_nPlainFreed;
  }
  std::free(block);  // NOLINT(cppcoreguidelines-no-malloc): see operator new[]
}

/**
 * @brief Every sized `delete []` of the program, as the unsized one.
 * @param block The block, or `nullptr`.
 * @param size The bytes, which the unsized one does not need.
 */
void operator delete[](void *block, [[maybe_unused]] std::size_t size) noexcept { operator delete[](block); }

namespace {

using prvsly::test::Check;

/// @brief The name every check of this test prints.
constexpr const char *kName = "Circle task without the C++ standard library";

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
   * @brief Takes its stack with `new []`, whose failure the task does not report.
   * @param suspended `TRUE` for a task that does not run before `Start()`, `FALSE` by default.
   */
  explicit PlainTask(boolean suspended = FALSE) : CTask(TASK_STACK_SIZE, suspended) {}

  /** @brief Counts the run. */
  void Run() override { ++s_nRuns; }
};

/** @brief A heap that fails leaves the task invalid and outside the scheduler, with nothing to give back. */
void TestHeapFailure() {
  const unsigned runs = s_nRuns;
  const unsigned freed = s_nFreed;
  s_bHeapFails = true;
  CheckedTask *task = new CheckedTask;
  Check(!task->IsValid() && CScheduler::StateOf(*task) == TaskStateUnknown, kName,
        "a stack the heap cannot give leaves the task invalid");
  Check(CScheduler::Get()->Registered() == nullptr, kName, "and the invalid task stays outside the scheduler");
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

/** @brief The constructor without a check takes its stack with `new []` and gives it back with `delete []`. */
void TestPlainStack() {
  const unsigned runs = s_nRuns;
  const unsigned allocated = s_nAllocated;
  const unsigned freed = s_nFreed;
  const unsigned plain_allocated = s_nPlainAllocated;
  const unsigned plain_freed = s_nPlainFreed;
  PlainTask *task = new PlainTask;
  Check(task->IsValid() && CScheduler::Get()->Registered() == task && CScheduler::StateOf(*task) == TaskStateReady,
        kName, "a task without the check joins the scheduler ready to run");
  Check(s_nPlainAllocated == plain_allocated + 1 && s_nAllocated == allocated, kName,
        "and its stack comes from new [], not from the checked heap");
  CScheduler::Get()->RunNext();
  Check(s_nRuns == runs + 1 && s_nPlainFreed == plain_freed + 1 && s_nFreed == freed, kName,
        "its end gives the stack back with delete [] once, and nothing to the checked heap");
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
  TestSuspendedCreation();
  return prvsly::test::Finish();
}
