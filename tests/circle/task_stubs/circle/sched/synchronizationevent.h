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
};

#endif  // PRVSLY_TESTS_CIRCLE_TASK_STUBS_SYNCHRONIZATIONEVENT_H_
