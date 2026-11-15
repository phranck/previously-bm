/**
 * @file core0_call.hpp
 * @brief Calls a function on core 0, the owner of Circle's scheduler and network.
 *
 * The caller's context stays on its stack until the call has returned. Core 0
 * runs the function at once. Core 1 receives it through the kernel's `CoreTask`
 * and waits for its completion. `core_task_threads_test.cpp` covers that
 * handoff across threads.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_CORE0_CALL_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_CORE0_CALL_HPP_

#include "core/concurrency/core_task.hpp"

namespace prvsly {

/**
 * @brief Runs one function on core 0 and returns only after it completed.
 * @param function The callable to run.
 * @param context The caller-owned context passed to the callable.
 */
void RunOnCore0(CoreTask::Function function, void *context);

/**
 * @brief Calls a function without a return value on core 0.
 * @param function The callable.
 */
template <typename Function>
void CallOnCore0(Function function) {
  struct Context {
    Function *function;
  } context{&function};
  RunOnCore0([](void *raw) {
    Context &call = *static_cast<Context *>(raw);
    (*call.function)();
  }, &context);
}

/**
 * @brief Calls a function with a return value on core 0.
 * @tparam Result The callable's result, stored in the caller's context.
 * @param function The callable.
 * @return What the callable returned on core 0.
 */
template <typename Result, typename Function>
Result EvaluateOnCore0(Function function) {
  struct Context {
    Function *function;
    Result result;
  } context{&function, Result{}};
  RunOnCore0([](void *raw) {
    Context &call = *static_cast<Context *>(raw);
    call.result = (*call.function)();
  }, &context);
  return context.result;
}

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_CORE0_CALL_HPP_
