/**
 * @file job_task.hpp
 * @brief The Circle task the admin's long jobs run in, so the admin's own task answers requests while one runs.
 *
 * A stop, a restart of the NeXT and a switching off of the Pi wait for
 * NeXTSTEP for up to minutes (`admin::KioskJob`), and a software lookup, the
 * download of a CD image and the fetch of a disk system's archive wait for the
 * network. Run in the admin's task,
 * each wait would hold every other request until it ended; here the job waits
 * in a task of its own (`SleepAsATask()`), one task for each kind of job, and
 * Circle's scheduler gives the admin's task its turns meanwhile. The two tasks and the emulator take turns
 * on one core, so the job's record needs no atomics: the admin's task reads
 * it only between two of the job's waits.
 *
 * Source: Circle, `include/circle/sched/task.h` (`CTask`), and
 * `include/circle/sched/scheduler.h` (`CScheduler::MsSleep()`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_JOB_TASK_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_JOB_TASK_HPP_

#include "boards/raspberry-pi/admin/admin_task.hpp"
#include "interface/admin-frame/job_runner.hpp"

#include <circle/sched/task.h>

namespace prvsly {

/// How long the task sleeps between two looks for a job while it has none: `10` ms, so a job begins within that of its request. The admin's task steps every `kAdminStepMilliseconds`, `5`, and the scheduler gives each task a turn about every 16 ms anyway, so a shorter look would only spend task switches.
inline constexpr unsigned kJobTaskPollMilliseconds = 10;

/// The task's stack: `kAdminTaskStackBytes`, 64 KiB, as the admin's own task has. A job keeps its pictures of the screen on the heap (`admin::Kiosk`), and mbed TLS its session, so the stack holds the calls and a fetch's `fetch::kReceiveBytes`, 16 KiB, of received bytes, which it takes only once the TLS handshake has returned.
inline constexpr unsigned kJobTaskStackBytes = kAdminTaskStackBytes;

/// The name of the task the stops, restarts and switchings off run in, in Circle's list of tasks: `"admin-jobs"`.
inline constexpr const char *kJobTaskName = "admin-jobs";

/// The name of the task the software lookups run in: `"admin-lookup"`.
inline constexpr const char *kLookupTaskName = "admin-lookup";

/// The name of the task the downloads of CD images run in: `"admin-download"`.
inline constexpr const char *kDownloadTaskName = "admin-download";

/// The name of the task the fetches of a disk system's archive run in: `"admin-systems"`.
inline constexpr const char *kSystemFetchTaskName = "admin-systems";

/// The name of the task the lookups and installs of a release run in: `"admin-update"`.
inline constexpr const char *kUpdateTaskName = "admin-update";

/** @brief Runs the admin's long jobs of one kind, one at a time, for as long as the Pi runs. */
class JobTask final : public CTask, public admin::JobRunner {
public:
  /**
   * @brief A task that registers itself with the scheduler, which runs it from then on; it has no job yet.
   * @param name Its name in Circle's list of tasks: `kJobTaskName`, `kLookupTaskName`, `kDownloadTaskName`, `kSystemFetchTaskName` or `kUpdateTaskName`; it lives as long as the Pi runs.
   */
  explicit JobTask(const char *name);

  /**
   * @brief Takes a job, which the task runs at its next look.
   * @param job The job; it outlives the run.
   * @return `true` once taken; `false` while the task still has another, which it then keeps.
   */
  [[nodiscard]] bool Begin(admin::Job &job) override;

  /** @brief The task's work: looks for a job every `kJobTaskPollMilliseconds`, and runs each it is given whole, for ever. */
  void Run() override;

private:
  admin::Job *m_pJob = nullptr;  ///< The job taken and not yet run to its end; `nullptr` while the task has none, which is the default.
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_JOB_TASK_HPP_
