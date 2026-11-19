/**
 * @file synchronizationevent.h
 * @brief A no-wait synchronization event for task-creation host tests.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_TESTS_CIRCLE_TASK_STUBS_SYNCHRONIZATIONEVENT_H_
#define PRVSLY_TESTS_CIRCLE_TASK_STUBS_SYNCHRONIZATIONEVENT_H_

/** @brief An event whose waits return immediately in single-threaded tests. */
class CSynchronizationEvent {
public:
  /** @brief Marks the event as set without blocking. */
  void Set() {}
  /** @brief Returns immediately instead of waiting. */
  void Wait() {}
  /**
   * @brief Returns immediately instead of waiting, as `CTask::WaitForTermination()` calls it.
   * @param caller The return address of the caller of `CTask`, which Circle's event passes to the scheduler's report
   *        of a wait on a secondary core; any, and the double reads nothing from it.
   */
  void Wait([[maybe_unused]] const void *caller) {}
};

#endif  // PRVSLY_TESTS_CIRCLE_TASK_STUBS_SYNCHRONIZATIONEVENT_H_
