/**
 * @file core_call.hpp
 * @brief Calls a callable through a runner that runs a `CoreTask` function on
 *        another core, and gives back what it returned.
 *
 * A runner takes a plain function and its context and returns once the
 * function has run, where the runner decides. The Pi has two:
 * `RunOnCore0()` (`boards/raspberry-pi/circle/core0_call.hpp`) for core 1's
 * calls to core 0, and `RunOnCardCore()`
 * (`boards/raspberry-pi/circle/card_core_call.hpp`) for core 0's card calls.
 * The callable and its result stay on the caller's stack until the runner
 * returns.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_CONCURRENCY_CORE_CALL_HPP_
#define PRVSLY_CORE_CONCURRENCY_CORE_CALL_HPP_

#include "core/concurrency/core_task.hpp"

namespace prvsly {

/// A runner: runs the function with its context where it decides, and returns once the function has.
using CoreRunner = void (*)(CoreTask::Function function, void *context);

/**
 * @brief Calls a callable without a result through a runner.
 * @param runner Where it runs, not null.
 * @param function The callable, run once.
 */
template <typename Function>
void CallThrough(CoreRunner runner, Function function) {
  struct Context {
    Function *function;
  } context{&function};
  runner([](void *raw) {
    Context &call = *static_cast<Context *>(raw);
    (*call.function)();
  }, &context);
}

/**
 * @brief Calls a callable with a result through a runner.
 * @tparam Result The callable's result, kept in the caller's context.
 * @param runner Where it runs, not null.
 * @param function The callable, run once.
 * @return What the callable returned.
 */
template <typename Result, typename Function>
Result EvaluateThrough(CoreRunner runner, Function function) {
  struct Context {
    Function *function;
    Result result;
  } context{&function, Result{}};
  runner([](void *raw) {
    Context &call = *static_cast<Context *>(raw);
    call.result = (*call.function)();
  }, &context);
  return context.result;
}

}  // namespace prvsly

#endif  // PRVSLY_CORE_CONCURRENCY_CORE_CALL_HPP_
