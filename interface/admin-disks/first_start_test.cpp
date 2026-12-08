//
// first_start_test.cpp
//
// Tests the first start's fetch (interface/admin-disks/first_start.hpp): it
// waits for the network, starts the fetch once, follows the record through
// fetching and unpacking to the disk on the card, keeps a failure until it is
// tried again, and does nothing for a card that names no system.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/admin-disks/first_start.hpp"

#include "core/testing/check.hpp"
#include "interface/admin-disks/system_fetcher.hpp"

#include <cstdint>
#include <string_view>

namespace {

using prvsly::admin::FirstStart;
using prvsly::admin::FirstStartPhase;
using prvsly::admin::JobFailure;
using prvsly::admin::JobRecord;
using prvsly::admin::KnownSystem;
using prvsly::test::Check;

constexpr const char *kName = "first start";

/// The reason the tests' failed fetch names.
constexpr std::string_view kReason = "setup.cannot-fetch";

/** @brief A fetch whose record the test sets, which counts its starts. */
class TestStarter final : public prvsly::admin::FetchStarter {
public:
  [[nodiscard]] bool StartFetch(const KnownSystem &system, double now) override {
    if (busy) {
      return false;
    }
    ++starts;
    record = JobRecord::Begun(prvsly::admin::kJobFetch, &system, "system", static_cast<std::int64_t>(now));
    record.doing = prvsly::admin::kFetchDoingFetching;
    return true;
  }

  [[nodiscard]] const JobRecord *FetchRecord() const override { return starts == 0 ? nullptr : &record; }

  JobRecord record{};  ///< The fetch's record; none begun at the start.
  int starts = 0;      ///< How often a fetch started; `0` at the start.
  bool busy = false;   ///< Whether another job runs; `false` at the start.
};

void TestNone() {
  FirstStart none(nullptr);
  TestStarter starter;
  none.Step(true, starter, 1.0);
  Check(none.State().phase == FirstStartPhase::kNone && none.System() == nullptr && starter.starts == 0, kName,
        "a card that names no system fetches nothing");
}

void TestThrough() {
  const KnownSystem &system = *prvsly::admin::FindSystem(prvsly::admin::kDefaultSystem);
  FirstStart first(&system);
  TestStarter starter;
  first.Step(false, starter, 1.0);
  Check(first.State().phase == FirstStartPhase::kNetwork && first.System() == &system && starter.starts == 0, kName,
        "it waits for the network's address to fetch the system the card names");
  starter.busy = true;
  first.Step(true, starter, 2.0);
  Check(first.State().phase == FirstStartPhase::kNetwork && starter.starts == 0, kName, "and for another job to end");
  starter.busy = false;
  first.Step(true, starter, 3.0);
  starter.record.part_of = system.archive_bytes;
  starter.record.part_done = 1000;
  first.Step(true, starter, 4.0);
  Check(first.State().phase == FirstStartPhase::kFetching && first.State().part_done == 1000 && first.State().part_of == system.archive_bytes &&
            starter.starts == 1,
        kName, "then starts the fetch once, and says how much of the archive arrived");
  starter.record.doing = prvsly::admin::kFetchDoingUnpacking;
  starter.record.part_done = 2000;
  starter.record.part_of = prvsly::admin::kUnpackedBytes;
  first.Step(true, starter, 5.0);
  Check(first.State().phase == FirstStartPhase::kUnpacking && first.State().part_done == 2000 && first.State().part_of == prvsly::admin::kUnpackedBytes,
        kName, "and how much of the disk is unpacked");
  starter.record.Succeed(6.0);
  first.Step(true, starter, 6.0);
  Check(first.State().phase == FirstStartPhase::kDone && starter.starts == 1, kName, "until the disk is on the card");
}

void TestFailed() {
  const KnownSystem &system = *prvsly::admin::FindSystem("openstep-4.2");
  FirstStart first(&system);
  TestStarter starter;
  first.Step(true, starter, 1.0);
  starter.record.Fail(JobFailure::OfSystem(kReason), 2.0);
  first.Step(true, starter, 2.0);
  first.Step(true, starter, 3.0);
  Check(first.State().phase == FirstStartPhase::kFailed && first.State().reason == kReason && starter.starts == 1, kName,
        "a failed fetch stays failed, with its reason, and starts no other");
  first.Retry();
  first.Step(true, starter, 4.0);
  Check(first.State().phase == FirstStartPhase::kFetching && starter.starts == 2, kName, "until it is tried again");
}

}  // namespace

int main() {
  TestNone();
  TestThrough();
  TestFailed();
  return prvsly::test::Finish();
}
