/**
 * @file job_record.hpp
 * @brief The record of one of the admin's long jobs, which `GET /api/setup` answers as `progress` for the jobs about the disks and `GET /api/update` for the update, and the clock its starts are told by.
 *
 * Every job about the disks has one step: a copy (`copy_job.hpp`) and a put
 * back write one file, and a fetch (`interface/admin-setup/system_fetch.hpp`)
 * fetches and unpacks one disk. The update of the admin's own release
 * (`interface/admin-update/release_update.hpp`) takes two. The record is the shape of what the Python admin's
 * helper writes about a job (`setup.Work.reading` in phranck/previously): the
 * job, its step, how far the step is, and how it ended. A refusal is a record
 * too, ended at once. Pure, so `job_record_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_DISKS_JOB_RECORD_HPP_
#define PRVSLY_INTERFACE_ADMIN_DISKS_JOB_RECORD_HPP_

#include "interface/admin-disks/known_systems.hpp"
#include "interface/admin-json/json_writer.hpp"

#include <cstdint>
#include <optional>
#include <string_view>

namespace prvsly::admin {

/** @brief Why a job did not go through, as the record names it. */
struct JobFailure {
  std::string_view reason{};  ///< The told reason, such as `setup.no-room`; empty by default, which is no failure.
  bool with_name = false;     ///< Whether the reason carries the system's `name`; `false` by default.
  bool with_room = false;     ///< Whether it carries `free` and `needed`; `false` by default.
  std::uint64_t free = 0;     ///< The free bytes, for `with_room`; `0` by default.
  std::uint64_t needed = 0;   ///< The bytes the job needs, for `with_room`; `0` by default.
  std::string_view value_key{};  ///< The member of a value the reason carries that is not the system's, such as `name` for a file or `version`; empty by default, which carries none.
  std::string_view value{};      ///< That value's text, which outlives the record, such as `SHA256SUMS`; empty by default.

  /**
   * @brief A failure that names nothing but its reason.
   * @param reason The told reason.
   * @return The failure.
   */
  [[nodiscard]] static JobFailure Of(std::string_view reason) {
    JobFailure failure;
    failure.reason = reason;
    return failure;
  }

  /**
   * @brief A failure that names the system's name beside its reason.
   * @param reason The told reason.
   * @return The failure, `with_name`.
   */
  [[nodiscard]] static JobFailure OfSystem(std::string_view reason) {
    JobFailure failure = Of(reason);
    failure.with_name = true;
    return failure;
  }

  /**
   * @brief A failure that names a value of its own beside its reason, such as the file that could not be fetched.
   * @param reason The told reason.
   * @param key The member the value is written as, such as `name` or `version`.
   * @param value Its text, which outlives the record.
   * @return The failure.
   */
  [[nodiscard]] static JobFailure OfValue(std::string_view reason, std::string_view key, std::string_view value) {  // NOLINT(bugprone-easily-swappable-parameters): the reason, then the member and its text, as the record writes them
    JobFailure failure = Of(reason);
    failure.value_key = key;
    failure.value = value;
    return failure;
  }

  /**
   * @brief A failure for too little room, which names the system, the free bytes and the bytes needed.
   * @param reason The told reason, `setup.no-room`.
   * @param free The free bytes.
   * @param needed The bytes the job needs.
   * @return The failure, `with_name` and `with_room`.
   */
  [[nodiscard]] static JobFailure OfRoom(std::string_view reason, std::uint64_t free, std::uint64_t needed) {  // NOLINT(bugprone-easily-swappable-parameters): the free bytes, then the bytes needed, as the record names them
    JobFailure failure = OfSystem(reason);
    failure.with_room = true;
    failure.free = free;
    failure.needed = needed;
    return failure;
  }
};

/**
 * @brief A time on the server's clock as a record's whole seconds.
 * @param now The time in seconds.
 * @return Its whole seconds, rounded down.
 */
[[nodiscard]] std::int64_t RecordSeconds(double now);

/** @brief One job's record: what it is, which of its steps it is at and how far that step is, and how it ended. */
struct JobRecord {
  std::string_view job{};                ///< The job, such as `back-up` or `fetch`; empty by default, which is no job begun.
  const KnownSystem *system = nullptr;   ///< Its system; `nullptr` by default and for one the request did not name.
  std::string_view step{};               ///< The step it is at, such as `copy` or `system`; empty by default.
  std::int64_t step_number = 1;          ///< Which step that is, from `1` to `step_count`; `1` by default, a job's only step.
  std::int64_t step_count = 1;           ///< How many steps the job takes; `1` by default, as every job about the disks takes one.
  std::int64_t started_at = 0;           ///< When it started, in whole seconds, each job later than the one before (`JobStarts`); `0` by default.
  std::int64_t finished_at = 0;          ///< When it ended, in whole seconds, never before `started_at`; `0` by default.
  bool running = false;                  ///< Whether it runs, which writes `finished_at`, `ok` and `failed` as `null`; `false` by default.
  bool ok = false;                       ///< Whether it went through, once it ended; `false` by default.
  std::uint64_t part_done = 0;           ///< How far the step is while it runs, such as the bytes written so far; `0` by default.
  std::uint64_t part_of = 0;             ///< What the step comes to in all, in the same unit; `0` by default.
  std::string_view doing{};              ///< What the step does now, which the page says as `installer.doing.<doing>`, such as `copying`; empty by default.
  JobFailure failure{};                  ///< Why it did not go through, once it failed; no failure by default.
  bool changed = false;                  ///< Whether the step wrote to the card, which the record lists in `changed`; `false` by default.
  bool undone = false;                   ///< Whether a failure removed what the step wrote, which the record lists in `undone`; `false` by default.

  /**
   * @brief A record of a job that starts now and runs, at its first step of one.
   * @param job The job.
   * @param system Its system, or `nullptr`.
   * @param step Its first step.
   * @param started_at When it starts, from `JobStarts::Next()`.
   * @return The record, running.
   */
  [[nodiscard]] static JobRecord Begun(std::string_view job, const KnownSystem *system, std::string_view step, std::int64_t started_at);

  /**
   * @brief Ends the job as gone through.
   * @param now The time in seconds.
   */
  void Succeed(double now);

  /**
   * @brief Ends the job as failed.
   * @param why Why.
   * @param now The time in seconds.
   */
  void Fail(const JobFailure &why, double now);
};

/**
 * @brief Writes a record as an object, the shape of the Python helper's `setup.Work.reading`.
 *
 * The members are `do`, `system` (the identifier, or `null`), `machine`
 * (always `null`, since no job here writes a fresh configuration),
 * `started_at`, `finished_at`, `ok`, `step`, `done` and `of` (`step_number`
 * and `step_count`), `part` (`done`, `of` and `doing` while it runs, `null`
 * once it ended), `failed` (`step`, `reason`, and `name`, `free` and `needed`
 * or the failure's own value where it carries them, or `null`), `undone` and
 * `changed`.
 *
 * @param out The writer, where a value may go.
 * @param record The record; one with a job.
 */
void WriteJobRecord(json::Writer &out, const JobRecord &record);

/** @brief The clock the jobs' starts are told by, so each job starts later than the one before, whichever job it is. */
class JobStarts {
public:
  /**
   * @brief When a job that starts now starts, as its record says it.
   *
   * The page tells a new job from the one before by its start, so a job that
   * starts in the same second as the last one is moved on by a second.
   *
   * @param now The time in seconds on the server's clock.
   * @return The whole seconds of @p now for the first job; for each later one, at least one more than the last.
   */
  [[nodiscard]] std::int64_t Next(double now);

private:
  std::optional<std::int64_t> m_Last;  ///< When the last job started; none before the first.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_DISKS_JOB_RECORD_HPP_
