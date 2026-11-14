/**
 * @file function_job.hpp
 * @brief One function a worker runs as a job in the shared work queue.
 *
 * The caller keeps the context alive until the job is idle again. As with every
 * `Job`, a post while the function runs makes it run once more afterwards.
 * `function_job_test.cpp` covers the call and the busy interval on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_CONCURRENCY_FUNCTION_JOB_HPP_
#define PRVSLY_CORE_CONCURRENCY_FUNCTION_JOB_HPP_

#include "core/concurrency/core_task.hpp"
#include "core/concurrency/work_queue.hpp"

namespace prvsly {

/** @brief A job that calls one function with the context it was given. */
class FunctionJob final : public Job {
public:
  /**
   * @brief Makes a job for a function and its context.
   * @param function The function, not null.
   * @param context What the function gets, kept alive until `Idle()` is true.
   */
  FunctionJob(CoreTask::Function function, void *context) : m_pFunction(function), m_pContext(context) {}

  /** @brief Calls the function on the worker that took the job. */
  void Run() override { m_pFunction(m_pContext); }

private:
  CoreTask::Function m_pFunction;  ///< The function to call.
  void *m_pContext;                ///< What the function gets.
};

}  // namespace prvsly

#endif  // PRVSLY_CORE_CONCURRENCY_FUNCTION_JOB_HPP_
