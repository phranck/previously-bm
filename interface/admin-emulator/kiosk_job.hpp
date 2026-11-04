/**
 * @file kiosk_job.hpp
 * @brief The one stop, restart or switching off of the Pi at a time, run as a long job while the admin goes on answering, and the record of how it stands.
 *
 * Each of the three shuts NeXTSTEP down first (`Kiosk::Stop()`), which takes
 * up to `kShutdownSeconds` after a wait of up to `kBootedAfterSeconds` for a
 * still screen. The job runs where the routes' runner runs it (`JobRunner`):
 * on the Pi in a Circle task of its own, so the admin answers every other
 * request meanwhile; without a runner at once, inside its request. The status
 * answers the record as `job`, the same place the page reads `running` and
 * `held` from, so a page that asks while a stop runs sees that it runs:
 *
 * ```json
 * "job": {"do": "stop", "state": "running", "reason": null}
 * ```
 *
 * `do` is `kJobStop`, `kJobRestart` or `kJobPowerOff`; `state` is
 * `kJobRunning`, `kJobDone` or `kJobFailed`; `reason` is the outcome's, one of
 * `Kiosk`'s reasons, once the job has ended. Before the first job since the
 * admin started, `job` is `null`.
 *
 * Pure, so `emulator_routes_test.cpp` tests it on the host through the routes.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_EMULATOR_KIOSK_JOB_HPP_
#define PRVSLY_INTERFACE_ADMIN_EMULATOR_KIOSK_JOB_HPP_

#include "interface/admin-emulator/kiosk.hpp"
#include "interface/admin-frame/job_runner.hpp"
#include "interface/admin-json/json_writer.hpp"

#include <cstdint>
#include <string_view>

namespace prvsly::admin {

/// The record's `do` for `POST /api/kiosk/stop`: `"stop"`.
inline constexpr std::string_view kJobStop = "stop";
/// The record's `do` for `POST /api/kiosk/restart`: `"restart"`.
inline constexpr std::string_view kJobRestart = "restart";
/// The record's `do` for `POST /api/pi/poweroff`: `"poweroff"`, the same word as its answer's `action`.
inline constexpr std::string_view kJobPowerOff = "poweroff";

/// The record's `state` while the job runs: `"running"`.
inline constexpr std::string_view kJobRunning = "running";
/// The record's `state` once the job did what was asked: `"done"`.
inline constexpr std::string_view kJobDone = "done";
/// The record's `state` once it ended without that: `"failed"`.
inline constexpr std::string_view kJobFailed = "failed";

/// A stop, a restart, a start or a switching off of the Pi was asked while a job runs or its answer is not out yet, so nothing was asked of the NeXT: answered `409`.
inline constexpr std::string_view kReasonKioskBusy = "emulator.busy";

/** @brief Which job runs. */
enum class KioskJobKind : std::uint8_t {
  kStop,      ///< `Kiosk::Stop()`, for `POST /api/kiosk/stop`, recorded as `kJobStop`; the default.
  kRestart,   ///< `Kiosk::Restart()`, for `POST /api/kiosk/restart`, recorded as `kJobRestart`.
  kPowerOff,  ///< `Kiosk::Stop()`, after which the Pi switches off, for `POST /api/pi/poweroff`, recorded as `kJobPowerOff`.
};

/** @brief How the job stands. */
enum class KioskJobState : std::uint8_t {
  kNone,     ///< No job since the admin started, so the record is `null`; the default.
  kRunning,  ///< A job runs, recorded as `kJobRunning`.
  kDone,     ///< The last job did what was asked (`KioskOutcome::finished`), recorded as `kJobDone`.
  kFailed,   ///< The last job ended without that, recorded as `kJobFailed`.
};

/** @brief The one long job about the NeXT at a time, and its record. */
class KioskJob final : public Job {
public:
  /**
   * @brief A job with nothing begun.
   * @param kiosk The kiosk the jobs drive; it outlives the job.
   */
  explicit KioskJob(Kiosk &kiosk) : m_pKiosk(&kiosk) {}

  /**
   * @brief Whether a new job, or a start, has to wait.
   * @return `true` while a job runs, and after it while a connection still waits for its answer (`SetAwaited()`); `false` otherwise, and at the start.
   */
  [[nodiscard]] bool Busy() const { return m_State == KioskJobState::kRunning || m_bAwaited; }

  /**
   * @brief Begins a job; call it only while the job is not `Busy()`.
   * @param kind Which job.
   * @param runner Where it runs; `nullptr`, or a runner that does not take it, runs it at once, and then it has ended when the call returns.
   */
  void Begin(KioskJobKind kind, JobRunner *runner);

  /** @brief Runs the job whole on the kiosk and records how it ended; the runner calls it once, wherever it runs it. */
  void Work() override;

  /**
   * @brief How the job stands.
   * @return `kNone` until the first `Begin()`, `kRunning` while one runs, `kDone` or `kFailed` once it has ended.
   */
  [[nodiscard]] KioskJobState State() const { return m_State; }

  /**
   * @brief Which job runs or ran last.
   * @return The kind `Begin()` was given; `kStop` at the start.
   */
  [[nodiscard]] KioskJobKind Kind() const { return m_Kind; }

  /**
   * @brief What came of the last job.
   * @return Its outcome once it has ended; an empty outcome, not finished and with no reason, while it runs and at the start.
   */
  [[nodiscard]] const KioskOutcome &Outcome() const { return m_Outcome; }

  /**
   * @brief Says whether a connection waits for the job's answer, so no other job begins before it is out.
   * @param awaited `true` once the answer is left to the job (`Answer::Await()`); `false` once it is written or its connection ended without it.
   */
  void SetAwaited(bool awaited) { m_bAwaited = awaited; }

  /**
   * @brief Writes the record, the status's `job`: `null` before the first job, otherwise its `do`, its `state` and its `reason`, which is `null` while it runs.
   * @param out The writer, where a value may go.
   */
  void WriteRecord(json::Writer &out) const;

private:
  Kiosk *m_pKiosk;                                ///< The kiosk; never null.
  KioskJobKind m_Kind = KioskJobKind::kStop;      ///< Which job runs or ran last; `kStop` at the start.
  KioskJobState m_State = KioskJobState::kNone;   ///< How it stands; `kNone` at the start.
  KioskOutcome m_Outcome{};                       ///< What came of it; empty at the start and while one runs.
  bool m_bAwaited = false;                        ///< Whether a connection waits for its answer; `false` at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_EMULATOR_KIOSK_JOB_HPP_
