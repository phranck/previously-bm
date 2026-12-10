/**
 * @file job_record.cpp
 * @brief The record of the admin's one long job about the disks: see `job_record.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-disks/job_record.hpp"

#include <algorithm>
#include <cmath>

namespace prvsly::admin {

namespace {

constexpr std::string_view kKeyDo = "do";                   ///< The record's job.
constexpr std::string_view kKeySystem = "system";           ///< Its system's identifier, or `null`.
constexpr std::string_view kKeyMachine = "machine";         ///< The machine a fresh configuration describes, which no job here has: `null`.
constexpr std::string_view kKeyStartedAt = "started_at";    ///< When it started, in seconds.
constexpr std::string_view kKeyFinishedAt = "finished_at";  ///< When it ended, or `null` while it runs.
constexpr std::string_view kKeyOk = "ok";                   ///< Whether it went through, or `null` while it runs.
constexpr std::string_view kKeyStep = "step";               ///< The step.
constexpr std::string_view kKeyDone = "done";               ///< Which step it is at, from `1`; in `part`, how far the step is.
constexpr std::string_view kKeyOf = "of";                   ///< How many steps there are; in `part`, what the step comes to.
constexpr std::string_view kKeyPart = "part";               ///< How far the step is, or `null` once it ended.
constexpr std::string_view kKeyDoing = "doing";             ///< In `part`, what the step does.
constexpr std::string_view kKeyFailed = "failed";           ///< Why it failed, or `null`.
constexpr std::string_view kKeyReason = "reason";           ///< In `failed`, the told reason.
constexpr std::string_view kKeyName = "name";               ///< In `failed`, the system's name.
constexpr std::string_view kKeyFree = "free";               ///< In `failed`, the free bytes.
constexpr std::string_view kKeyNeeded = "needed";           ///< In `failed`, the bytes the job needs.
constexpr std::string_view kKeyUndone = "undone";           ///< The steps a failure reversed.
constexpr std::string_view kKeyChanged = "changed";         ///< The steps that changed the card.

/**
 * @brief A byte count as the JSON writer's whole number.
 * @param bytes Any count of a card's bytes, which stays far below the writer's largest number.
 * @return The count.
 */
std::int64_t Bytes(std::uint64_t bytes) { return static_cast<std::int64_t>(bytes); }

/**
 * @brief Writes a list that holds the step or nothing.
 * @param out The writer, where a value may go.
 * @param step The step.
 * @param listed Whether the list holds it.
 */
void WriteSteps(json::Writer &out, std::string_view step, bool listed) {
  out.BeginArray();
  if (listed) {
    out.String(step);
  }
  out.EndArray();
}

}  // namespace

std::int64_t RecordSeconds(double now) { return static_cast<std::int64_t>(std::floor(now)); }

JobRecord JobRecord::Begun(std::string_view job, const KnownSystem *system, std::string_view step, std::int64_t started_at) {
  JobRecord record;
  record.job = job;
  record.system = system;
  record.step = step;
  record.started_at = started_at;
  record.running = true;
  return record;
}

void JobRecord::Succeed(double now) {
  ok = true;
  failure = JobFailure{};
  // A start moves a record on by a second when the last one started in the same second, so the end follows it.
  finished_at = std::max(RecordSeconds(now), started_at);
  running = false;
}

void JobRecord::Fail(const JobFailure &why, double now) {
  ok = false;
  failure = why;
  finished_at = std::max(RecordSeconds(now), started_at);
  running = false;
}

void WriteJobRecord(json::Writer &out, const JobRecord &record) {
  const bool running = record.running;
  out.BeginObject();
  out.Key(kKeyDo);
  out.String(record.job);
  out.Key(kKeySystem);
  if (record.system != nullptr) {
    out.String(record.system->identifier);
  } else {
    out.Null();
  }
  out.Key(kKeyMachine);
  out.Null();
  out.Key(kKeyStartedAt);
  out.Integer(record.started_at);
  out.Key(kKeyFinishedAt);
  if (running) {
    out.Null();
  } else {
    out.Integer(record.finished_at);
  }
  out.Key(kKeyOk);
  if (running) {
    out.Null();
  } else {
    out.Bool(record.ok);
  }
  out.Key(kKeyStep);
  out.String(record.step);
  out.Key(kKeyDone);
  out.Integer(record.step_number);
  out.Key(kKeyOf);
  out.Integer(record.step_count);
  out.Key(kKeyPart);
  if (running) {
    out.BeginObject();
    out.Key(kKeyDone);
    out.Integer(Bytes(record.part_done));
    out.Key(kKeyOf);
    out.Integer(Bytes(record.part_of));
    out.Key(kKeyDoing);
    out.String(record.doing);
    out.EndObject();
  } else {
    out.Null();
  }
  out.Key(kKeyFailed);
  if (running || record.ok) {
    out.Null();
  } else {
    const JobFailure &failure = record.failure;
    out.BeginObject();
    out.Key(kKeyStep);
    out.String(record.step);
    out.Key(kKeyReason);
    out.String(failure.reason);
    if (failure.with_name && record.system != nullptr) {
      out.Key(kKeyName);
      out.String(record.system->name);
    }
    if (!failure.value_key.empty()) {
      out.Key(failure.value_key);
      out.String(failure.value);
    }
    if (failure.with_room) {
      out.Key(kKeyFree);
      out.Integer(Bytes(failure.free));
      out.Key(kKeyNeeded);
      out.Integer(Bytes(failure.needed));
    }
    out.EndObject();
  }
  out.Key(kKeyUndone);
  WriteSteps(out, record.step, record.undone);
  out.Key(kKeyChanged);
  WriteSteps(out, record.step, record.changed);
  out.EndObject();
}

std::int64_t JobStarts::Next(double now) {
  const std::int64_t seconds = RecordSeconds(now);
  m_Last = m_Last ? std::max(seconds, *m_Last + 1) : seconds;
  return *m_Last;
}

}  // namespace prvsly::admin
