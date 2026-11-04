//
// file_sync_test.cpp
//
// Tests when the NeXT's files are pushed out to the card
// (core/next/file_sync.hpp): nothing while nothing was written, a sync once
// the NeXT stopped writing for the quiet time, a sync at the busy time while
// it keeps writing, the busy time counted from the first write that waits,
// and the counts of writes, bytes and syncs.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/next/file_sync.hpp"

#include "core/testing/check.hpp"

namespace {

using prvsly::next::FileSync;
using prvsly::test::Check;

constexpr const char *kName = "file sync";
/// A time the tests start from, in seconds.
constexpr double kStart = 100.0;
/// A write's size in the tests: a NeXT disk sector, `512` bytes.
constexpr std::uint32_t kSector = 512;
/// The step of the clock while the NeXT keeps writing, in seconds: a tick
/// every `0.5`.
constexpr double kStep = 0.5;

void TestNothingWritten() {
  FileSync sync;
  Check(!sync.Due(kStart) && !sync.Due(kStart + FileSync::kBusySeconds * 10.0), kName, "nothing written, nothing to sync");
  sync.Synced();
  Check(sync.Syncs() == 0, kName, "a sync without a write is not counted");
}

void TestQuiet() {
  FileSync sync;
  sync.Written(kStart, kSector);
  Check(!sync.Due(kStart) && !sync.Due(kStart + FileSync::kQuietSeconds - kStep), kName,
        "a write is not synced while the NeXT may write more");
  Check(sync.Due(kStart + FileSync::kQuietSeconds), kName, "it is once the NeXT was quiet for the quiet time");
  sync.Synced();
  Check(!sync.Due(kStart + FileSync::kQuietSeconds) && !sync.Due(kStart + FileSync::kBusySeconds * 10.0), kName,
        "and then nothing waits");
}

/**
 * @brief Writes a sector every `kStep` seconds until the sync is due.
 * @param sync The sync.
 * @param first When the first write is, in seconds.
 * @return The seconds from the first write until the sync was due.
 */
double SecondsUntilDue(FileSync &sync, double first) {
  double now = first;
  sync.Written(now, kSector);
  while (!sync.Due(now)) {
    now += kStep;
    sync.Written(now, kSector);
  }
  return now - first;
}

void TestBusy() {
  FileSync sync;
  Check(SecondsUntilDue(sync, kStart) == FileSync::kBusySeconds, kName,
        "a NeXT that keeps writing is synced at the busy time, counted from the first write that waited");
  sync.Synced();
  Check(SecondsUntilDue(sync, kStart + 100.0) == FileSync::kBusySeconds, kName,
        "and again at the busy time, counted from the first write after the sync");
}

void TestCounts() {
  FileSync sync;
  sync.Written(kStart, kSector);
  sync.Written(kStart, kSector * 2);
  sync.Synced();
  sync.Synced();
  sync.Written(kStart + 1.0, kSector);
  sync.Synced();
  Check(sync.Writes() == 3 && sync.Bytes() == kSector * 4ULL && sync.Syncs() == 2, kName,
        "writes and their bytes are counted, and the syncs that had a write waiting");
}

}  // namespace

int main() {
  TestNothingWritten();
  TestQuiet();
  TestBusy();
  TestCounts();
  return prvsly::test::Finish();
}
