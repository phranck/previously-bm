/**
 * @file background_task.cpp
 * @brief Runs a C function once as a Circle task.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "host/system.h"

#include "boards/raspberry-pi/circle/core0_call.hpp"

#include <circle/sched/task.h>

namespace {

/**
 * @brief Runs a C function once, as a Circle task; the scheduler deletes it
 *        when it ends. `prvsly_run_in_background()` makes one.
 */
class BackgroundTask : public CTask {
public:
  /**
   * @brief Registers the task with Circle's scheduler, which runs it the
   *        next time core 0 lets the tasks run.
   * @param function The function, not `NULL`.
   * @param argument What it gets, any.
   */
  BackgroundTask(void (*function)(void *), void *argument) : m_pFunction(function), m_pArgument(argument) {}

  /** @brief Runs the function, once. */
  void Run() override { m_pFunction(m_pArgument); }

private:
  void (*m_pFunction)(void *);  ///< The function, from the constructor.
  void *m_pArgument;            ///< What it gets, from the constructor.
};

}  // namespace

// Circle's scheduler owns a task once it is constructed, and deletes it when
// it ends, which the analyzer can't see. Core 0 makes it, since Circle's
// scheduler stops the system at a task made on another core.
// NOLINTBEGIN(cppcoreguidelines-owning-memory,clang-analyzer-cplusplus.NewDeleteLeaks)
int prvsly_run_in_background(void (*fn)(void *arg), void *arg) {
  return prvsly::EvaluateOnCore0<int>([fn, arg] {
    static_cast<void>(new BackgroundTask(fn, arg));
    return 1;
  });
}
// NOLINTEND(cppcoreguidelines-owning-memory,clang-analyzer-cplusplus.NewDeleteLeaks)
