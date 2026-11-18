/**
 * @file background_task.cpp
 * @brief Runs a C function once as a Circle task.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "host/system.h"

#include "boards/raspberry-pi/circle/core0_call.hpp"
#include "boards/raspberry-pi/circle/task_creation.hpp"

#include <circle/sched/task.h>

#include <new>

namespace {

/**
 * @brief Runs a C function once, as a Circle task; the scheduler deletes it
 *        when it ends. `prvsly_run_in_background()` makes one.
 */
class BackgroundTask : public CTask {
public:
  /**
   * @brief Registers the task with Circle's scheduler when its stack exists.
   * @param function The function, not `NULL`.
   * @param argument What it gets, any.
   */
  BackgroundTask(void (*function)(void *), void *argument) : CTask(TASK_STACK_SIZE, FALSE, TaskCreationChecked), m_pFunction(function), m_pArgument(argument) {}

  /** @brief Runs the function, once. */
  void Run() override { m_pFunction(m_pArgument); }

private:
  void (*m_pFunction)(void *);  ///< The function, from the constructor.
  void *m_pArgument;            ///< What it gets, from the constructor.
};

}  // namespace

// A successful task belongs to Circle's scheduler and is deleted when it ends,
// which the analyzer can't see.
// NOLINTBEGIN(cppcoreguidelines-owning-memory,clang-analyzer-cplusplus.NewDeleteLeaks)
int prvsly_run_in_background(void (*fn)(void *arg), void *arg) {
  return prvsly::EvaluateOnCore0<int>([fn, arg] {
    return prvsly::CheckTaskCreation(new (std::nothrow) BackgroundTask(fn, arg)) != nullptr ? 1 : 0;
  });
}
// NOLINTEND(cppcoreguidelines-owning-memory,clang-analyzer-cplusplus.NewDeleteLeaks)
