//
// disk_tally_test.cpp
//
// Tests the NeXT's disk work added up (emulator/previous/machine/disk_tally.hpp):
// reads and writes counted apart with their bytes and times, a time rounded
// down only once over its sum, an end before its begin taking no time, the
// SCSI waits summed, and seconds turned into microseconds as the machine's
// time is.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "emulator/previous/machine/disk_tally.hpp"
#include "core/testing/check.hpp"

#include <cstdint>

namespace {

using prvsly::machine::DiskTally;
using prvsly::machine::DiskTotals;
using prvsly::machine::FileAccess;
using prvsly::machine::MicrosecondsOf;
using prvsly::test::Check;

/// A sector's bytes, as a disk image is read and written: `512`.
constexpr std::uint32_t kSectorBytes = 512;
/// A write of eight sectors' bytes: `4096`.
constexpr std::uint32_t kPageBytes = 4096;

void TestReadsAndWritesApart() {
  const char *name = "reads and writes apart";
  DiskTally tally;
  tally.FileBegins({.access = FileAccess::Read, .bytes = kSectorBytes, .began = 10.0});
  Check(tally.FileEnds(10.25) == 0.25, name, "an end gives the access's seconds");
  tally.FileBegins({.access = FileAccess::Write, .bytes = kPageBytes, .began = 11.0});
  static_cast<void>(tally.FileEnds(11.5));
  tally.FileBegins({.access = FileAccess::Read, .bytes = kSectorBytes, .began = 12.0});
  static_cast<void>(tally.FileEnds(12.5));
  const DiskTotals totals = tally.Totals();
  Check(totals.file_reads == 2 && totals.file_read_bytes == 2 * kSectorBytes, name, "two reads with their bytes");
  Check(totals.file_read_microseconds == 750000, name, "and their time in microseconds");
  Check(totals.file_writes == 1 && totals.file_write_bytes == kPageBytes, name, "one write with its bytes");
  Check(totals.file_write_microseconds == 500000, name, "and its time on its own");
}

void TestRoundedOnceOverTheSum() {
  const char *name = "rounded once over the sum";
  DiskTally tally;
  // Each read takes 1.5 microseconds, so rounding each would lose a third.
  constexpr int kReads = 3;
  constexpr double kReadSeconds = 0.0000015;
  for (int read = 0; read < kReads; ++read) {
    tally.FileBegins({.access = FileAccess::Read, .bytes = kSectorBytes, .began = 0.0});
    static_cast<void>(tally.FileEnds(kReadSeconds));
  }
  Check(tally.Totals().file_read_microseconds == 4, name, "4.5 microseconds summed give 4");
}

void TestEndBeforeBegin() {
  const char *name = "end before begin";
  DiskTally tally;
  tally.FileBegins({.access = FileAccess::Write, .bytes = kSectorBytes, .began = 5.0});
  Check(tally.FileEnds(4.0) == 0.0, name, "an end before its begin takes no time");
  const DiskTotals totals = tally.Totals();
  Check(totals.file_writes == 1 && totals.file_write_microseconds == 0, name, "and still counts");
}

void TestScsiWaits() {
  const char *name = "SCSI waits";
  DiskTally tally;
  tally.ScsiTimeModeled(100);
  tally.ScsiTimeModeled(20700);
  tally.ScsiTimeModeled(-1);
  const DiskTotals totals = tally.Totals();
  Check(totals.scsi_transfers == 3, name, "every transfer counts");
  Check(totals.scsi_modeled_microseconds == 20800, name, "and a wait below 0 adds nothing");
  Check(totals.file_reads == 0 && totals.file_writes == 0, name, "apart from the file accesses");
}

void TestMicrosecondsOf() {
  const char *name = "microseconds of";
  Check(MicrosecondsOf(1.0) == 1000000, name, "a second is a million");
  Check(MicrosecondsOf(0.0000019) == 1, name, "rounded down");
  Check(MicrosecondsOf(0.0) == 0 && MicrosecondsOf(-2.0) == 0, name, "0 for 0 and below");
}

}  // namespace

int main() {
  TestReadsAndWritesApart();
  TestRoundedOnceOverTheSum();
  TestEndBeforeBegin();
  TestScsiWaits();
  TestMicrosecondsOf();
  return prvsly::test::Finish();
}
