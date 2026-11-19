/**
 * @file scheduler.h
 * @brief A one-task scheduler double for checked task-creation tests.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_TESTS_CIRCLE_TASK_STUBS_SCHEDULER_H_
#define PRVSLY_TESTS_CIRCLE_TASK_STUBS_SCHEDULER_H_

#include <circle/sched/task.h>

/** @brief Registers one task and runs or deletes it when the test says. */
class CScheduler {
public:
  /**
   * @brief Registers a task.
   * @param task The task, which must not replace one already registered.
   * @param caller The return address of the task's constructor, which Circle's `CTask` passes (`lib/sched/task.cpp`) for the scheduler's panic on a secondary core; any, and the double reads nothing from it.
   */
  void AddTask(CTask *task, [[maybe_unused]] const void *caller) {
    assert(m_pTask == nullptr);
    m_pTask = task;
  }

  /**
   * @brief Checks registration.
   * @param task The task to find.
   * @return `TRUE` when it is the registered task.
   */
  boolean IsValidTask(CTask *task) { return m_pTask == task ? TRUE : FALSE; }

  /** @brief The registered task. @return It, or `nullptr` for none. */
  [[nodiscard]] CTask *Registered() const { return m_pTask; }

  /**
   * @brief The state of a task, which only the scheduler may read.
   * @param task The task.
   * @return `TaskStateNew` for a task created suspended, `TaskStateReady` for
   *         one created ready, and `TaskStateUnknown` for a checked task
   *         whose stack could not be allocated.
   */
  static TTaskState StateOf(const CTask &task) { return task.GetState(); }

  /**
   * @brief Returns the scheduler used by the production task.
   * @return The one host double.
   */
  static CScheduler *Get() {
    static CScheduler scheduler;
    return &scheduler;
  }

  /** @brief Does nothing, as the test drives the task explicitly. */
  void Yield() {}

  /**
   * @brief Does nothing, as every call of the test runs on core 0, where Circle's check passes.
   * @param operation How Circle's panic names the call, such as `"Terminate"`; unused.
   * @param caller The return address the panic names; unused.
   */
  void PanicOnSecondaryCore([[maybe_unused]] const char *operation, [[maybe_unused]] const void *caller) {}

  /** @brief Runs the registered task once and deletes it after termination. */
  void RunNext() {
    CTask *task = m_pTask;
    if (task == nullptr) {
      return;
    }
    task->Run();
    task->SetState(TaskStateTerminated);
    m_pTask = nullptr;
    delete task;
  }

private:
  CTask *m_pTask = nullptr;  ///< The one registered task, or `nullptr`.
};

#endif  // PRVSLY_TESTS_CIRCLE_TASK_STUBS_SCHEDULER_H_
