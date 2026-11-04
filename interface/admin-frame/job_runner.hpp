/**
 * @file job_runner.hpp
 * @brief A long job of a route, such as shutting NeXTSTEP down, and the place it runs while the admin goes on answering.
 *
 * A route hands its job to a runner and returns. On the Pi the runner is a
 * Circle task of its own (`JobTask` in `boards/raspberry-pi/admin/job_task.hpp`),
 * so the job's waits let the admin's task answer the other requests
 * meanwhile. The route's answer waits for the job (`LateAnswer`), and the
 * connection asks at every step of the server whether it is done. A board
 * without a runner, the desktop admin and the tests, runs the job at once,
 * inside the request.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_FRAME_JOB_RUNNER_HPP_
#define PRVSLY_INTERFACE_ADMIN_FRAME_JOB_RUNNER_HPP_

namespace prvsly::admin {

/** @brief A long job: the work, which the runner calls once, wherever it runs it. */
class Job {
public:
  Job() = default;
  Job(const Job &) = delete;
  Job &operator=(const Job &) = delete;
  Job(Job &&) = delete;
  Job &operator=(Job &&) = delete;
  virtual ~Job() = default;

  /**
   * @brief Does the job, from its start to its end, and records how it ended before it returns.
   *
   * On the Pi it runs in the runner's task and may wait as long as the job
   * takes; the admin's task answers requests whenever it waits.
   */
  virtual void Work() = 0;
};

/** @brief Where a long job runs while the admin goes on answering. */
class JobRunner {
public:
  JobRunner() = default;
  JobRunner(const JobRunner &) = delete;
  JobRunner &operator=(const JobRunner &) = delete;
  JobRunner(JobRunner &&) = delete;
  JobRunner &operator=(JobRunner &&) = delete;
  virtual ~JobRunner() = default;

  /**
   * @brief Takes a job, which it runs later, away from the request that handed it over.
   * @param job The job; it outlives the run.
   * @return `true` once the job is taken, and then its `Work()` is called once; `false` if the runner still runs another, and then the job is not taken and the caller runs it itself.
   */
  [[nodiscard]] virtual bool Begin(Job &job) = 0;
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_FRAME_JOB_RUNNER_HPP_
