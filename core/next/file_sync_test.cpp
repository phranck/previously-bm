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

#include <cerrno>
#include <cstdio>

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

/// The descriptors from 3 through 29 that the front end syncs.
constexpr unsigned kDescriptors = 27;
std::size_t s_FlushCalls = 0;  ///< Flush calls observed by the probe.
std::size_t s_SyncCalls = 0;   ///< Fsync calls observed by the probe.
int s_FlushError = 0;          ///< Nonzero makes the probe's flush fail.
int s_SyncError = 0;           ///< errno for a failing sync, or zero.
int s_FailAt = -1;             ///< Descriptor to fail, zero for all, or -1 for none.

/** @brief Resets the operation probe. */
void ResetProbe() {
  s_FlushCalls = 0;
  s_SyncCalls = 0;
  s_FlushError = 0;
  s_SyncError = 0;
  s_FailAt = -1;
}

/** @brief Flushes as asked by the probe. @param file The stream. @return Zero or its error. */
int Flush(FILE *file) {
  static_cast<void>(file);
  ++s_FlushCalls;
  return s_FlushError;
}

/** @brief Syncs as asked by the probe. @param descriptor The descriptor. @return Zero or -1 with errno. */
int Sync(int descriptor) {
  ++s_SyncCalls;
  if (s_SyncError != 0 && (s_FailAt == 0 || descriptor == s_FailAt)) {
    errno = s_SyncError;
    return -1;
  }
  return 0;
}

void TestFilesSyncedBeforePendingClears() {
  ResetProbe();
  FileSync sync;
  sync.Written(kStart, kSector);
  Check(SynchronizeFiles(sync, Flush, Sync), kName, "a flush and every descriptor sync succeed");
  Check(s_FlushCalls == 1 && s_SyncCalls == kDescriptors && sync.Syncs() == 1 && !sync.Due(kStart + FileSync::kQuietSeconds), kName,
        "and only then the pending write becomes a completed sync");
}

void TestFlushFailureStaysPendingAndRetries() {
  ResetProbe();
  FileSync sync;
  sync.Written(kStart, kSector);
  s_FlushError = 1;
  Check(!SynchronizeFiles(sync, Flush, Sync) && s_SyncCalls == 0 && sync.Syncs() == 0, kName,
        "a flush failure performs no descriptor sync and clears nothing");
  Check(sync.Due(kStart + FileSync::kQuietSeconds), kName, "the write remains pending");
  s_FlushError = 0;
  Check(SynchronizeFiles(sync, Flush, Sync) && !sync.Due(kStart + FileSync::kQuietSeconds) && sync.Syncs() == 1,
        kName, "a later successful retry clears and counts it");
}

void TestDescriptorsThatAreNotOpenAreNotSyncFailures() {
  ResetProbe();
  FileSync sync;
  sync.Written(kStart, kSector);
  s_SyncError = EBADF;
  s_FailAt = 0;
  Check(SynchronizeFiles(sync, Flush, Sync), kName, "EBADF on the descriptor range means no open file, not a failed card");
  Check(s_SyncCalls == kDescriptors && sync.Syncs() == 1, kName, "every descriptor is checked and the pending write completes");
}

void TestSyncFailureStaysPendingAndOthersAreSynced() {
  ResetProbe();
  FileSync sync;
  sync.Written(kStart, kSector);
  s_SyncError = EIO;
  s_FailAt = 5;
  Check(!SynchronizeFiles(sync, Flush, Sync), kName, "a real sync failure is not ignored");
  Check(s_SyncCalls == kDescriptors && sync.Syncs() == 0 && sync.Due(kStart + FileSync::kQuietSeconds), kName,
        "other descriptors are still synced and the failed write remains pending");
  s_SyncError = 0;
  s_FailAt = -1;
  Check(SynchronizeFiles(sync, Flush, Sync) && sync.Syncs() == 1, kName, "a successful retry completes it");
}

}  // namespace

int main() {
  TestNothingWritten();
  TestQuiet();
  TestBusy();
  TestCounts();
  TestFilesSyncedBeforePendingClears();
  TestFlushFailureStaysPendingAndRetries();
  TestDescriptorsThatAreNotOpenAreNotSyncFailures();
  TestSyncFailureStaysPendingAndOthersAreSynced();
  return prvsly::test::Finish();
}
