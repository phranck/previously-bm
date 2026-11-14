/**
 * @file task_creation.hpp
 * @brief Checked creation of a Circle task and its stack.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_TASK_CREATION_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_TASK_CREATION_HPP_

#include <circle/sched/task.h>

#include <memory>
#include <type_traits>

namespace prvsly {

/**
 * @brief Keeps a task only when its object and stack were created and it joined the scheduler.
 * @tparam Task A `CTask` subclass.
 * @param task The newly created task, possibly `nullptr` or invalid after a stack failure.
 * @return @p task when the scheduler owns it; `nullptr` after deleting an invalid task or when @p task was already null.
 */
template <typename Task>
[[nodiscard]] Task *CheckTaskCreation(Task *task) {
  static_assert(std::is_base_of_v<CTask, Task>, "a checked creation belongs to a Circle task");
  std::unique_ptr<Task> owner{task};
  if (owner != nullptr && !owner->IsValid()) {
    return nullptr;
  }
  return owner.release();
}

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_TASK_CREATION_HPP_
