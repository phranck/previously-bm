/**
 * @file job_record_test.cpp
 * @brief Tests the record of a job about the disks (`job_record.hpp`): the record while it runs, once it went through and once it failed, and the clock that starts each job later than the last.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-disks/job_record.hpp"

#include "core/testing/check.hpp"
#include "interface/admin-disks/known_systems.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::FindSystem;
using prvsly::admin::JobFailure;
using prvsly::admin::JobRecord;
using prvsly::admin::JobStarts;
using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "job record";

/// What a record is written into: `2048` bytes, more than any record takes.
constexpr std::size_t kRecordBytes = 2048;

/// The time the records start at, in seconds on the server's clock: `1000.5`.
constexpr double kNow = 1000.5;

/**
 * @brief A record as JSON.
 * @param record The record.
 * @return Its text.
 */
std::string Written(const JobRecord &record) {
  std::array<char, kRecordBytes> buffer{};
  prvsly::json::Writer writer(buffer);
  prvsly::admin::WriteJobRecord(writer, record);
  return std::string(writer.Written());
}

/**
 * @brief Whether a text holds another.
 * @param text The text.
 * @param part The other.
 * @return `true` if it does.
 */
bool Has(std::string_view text, std::string_view part) { return text.find(part) != std::string_view::npos; }

/** @brief A running record says how far its step is, and nothing about how it ended. */
void TestRunning() {
  JobRecord record = JobRecord::Begun("fetch", FindSystem("nextstep-3.3"), "system", 1000);
  record.part_done = 5;
  record.part_of = 9;
  record.doing = "fetching";
  Check(Written(record) ==
            R"({"do":"fetch","system":"nextstep-3.3","machine":null,"started_at":1000,"finished_at":null,"ok":null,"step":"system","done":1,"of":1,)"
            R"("part":{"done":5,"of":9,"doing":"fetching"},"failed":null,"undone":[],"changed":[]})",
        kName, "a running record has the Python helper's shape");
}

/** @brief An ended record says how it ended, and never ends before it started. */
void TestEnded() {
  JobRecord done = JobRecord::Begun("back-up", FindSystem("nextstep-3.3"), "copy", 1001);
  done.changed = true;
  done.Succeed(kNow);
  const std::string written = Written(done);
  Check(Has(written, R"("finished_at":1001,"ok":true)") && Has(written, R"("part":null,"failed":null,"undone":[],"changed":["copy"])"), kName,
        "a record that went through ends no earlier than its start, and lists what it changed");

  JobRecord full = JobRecord::Begun("fetch", FindSystem("nextstep-3.3"), "system", 1000);
  full.Fail(JobFailure::OfRoom("setup.no-room", 7, 9), kNow);
  Check(Has(Written(full), R"("ok":false,"step":"system","done":1,"of":1,"part":null,"failed":{"step":"system","reason":"setup.no-room","name":"NeXTSTEP 3.3","free":7,"needed":9})"),
        kName, "a failed record says why, with the system's name and the room");

  JobRecord unnamed = JobRecord::Begun("fetch", nullptr, "system", 1000);
  unnamed.Fail(JobFailure::OfSystem("setup.no-system-named"), kNow);
  Check(Has(Written(unnamed), R"("system":null)") && Has(Written(unnamed), R"("failed":{"step":"system","reason":"setup.no-system-named"})"), kName,
        "a record of no system names none");
}

/** @brief A job of several steps says which it is at, and a failure names a value of its own. */
void TestStepsAndValues() {
  JobRecord update = JobRecord::Begun("update-tool", nullptr, "tool-package", 1000);
  update.step_count = 2;
  Check(Has(Written(update), R"("step":"tool-package","done":1,"of":2,)"), kName, "the first of two steps is done 1 of 2");
  update.step = "newest-tool";
  update.step_number = 2;
  update.Fail(JobFailure::OfValue("setup.not-what-was-expected", "name", "SHA256SUMS"), kNow);
  Check(Has(Written(update), R"("done":2,"of":2,"part":null,"failed":{"step":"newest-tool","reason":"setup.not-what-was-expected","name":"SHA256SUMS"})"), kName,
        "a failure with a value of its own writes it under its member");
}

/** @brief Each job starts later than the last, whichever job it is. */
void TestStarts() {
  JobStarts starts;
  Check(starts.Next(kNow) == 1000, kName, "the first start is the clock's second");
  Check(starts.Next(kNow) == 1001 && starts.Next(kNow) == 1002, kName, "a start in the same second moves on by one");
  Check(starts.Next(kNow + 100) == 1100, kName, "a later start is the clock's second again");
}

}  // namespace

int main() {
  TestRunning();
  TestEnded();
  TestStepsAndValues();
  TestStarts();
  return prvsly::test::Finish();
}
