/**
 * @file job_task.cpp
 * @brief The Circle task the admin's long jobs run in: see `job_task.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/job_task.hpp"

#include "boards/raspberry-pi/circle/task_sleep.hpp"

#include <new>

namespace prvsly {

namespace {

/// The task's name in Circle's list of tasks: `"admin-jobs"`.
constexpr const char *kJobTaskName = "admin-jobs";

}  // namespace

JobTask::JobTask() : CTask(kJobTaskStackBytes, FALSE, std::nothrow) {
  if (IsValid()) {
    SetName(kJobTaskName);
  }
}

bool JobTask::Begin(admin::Job &job) {
  if (m_pJob != nullptr) {
    return false;
  }
  m_pJob = &job;
  return true;
}

void JobTask::Run() {
  for (;;) {
    if (m_pJob == nullptr) {
      SleepAsATask(kJobTaskPollMilliseconds);
      continue;
    }
    // The job is let go only once it has ended, so a second one cannot be taken while it runs.
    m_pJob->Work();
    m_pJob = nullptr;
  }
}

}  // namespace prvsly
