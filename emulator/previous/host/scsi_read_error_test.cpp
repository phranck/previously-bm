//
// scsi_read_error_test.cpp
//
// Tests what the NeXT's SCSI disk reports when the image file cannot be read
// (third_party/previous/src/scsi.c, with the patches in patches/previous/
// applied): a read that fails ends in CHECK CONDITION with a medium error,
// the unrecovered read error code and the block in REQUEST SENSE's
// information bytes, and a read that succeeds stays GOOD. Writes also check
// that each attempt forms one profiler step. Sector reads and writes each
// report activity once, while a non-data command reports none.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"

#include <cstddef>
#include <cstdint>

extern "C" {
#include <scsi.h>

void prvsly_test_fail_reads(bool fail);
void prvsly_test_fail_writes(bool fail);
void prvsly_test_attach_hard_disk(uint8_t target, int64_t size);
void prvsly_test_reset_scsi_activity(void);
unsigned prvsly_test_scsi_activity_count(void);
}

namespace {

using prvsly::test::Check;

/// The SCSI initiator's ID the test selects the disk from: `7`.
constexpr uint8_t kInitiator = 7;
/// The disk's target ID: `0`.
constexpr uint8_t kTarget = 0;
/// The IDENTIFY message for LUN `0`, which scsi.c takes the LUN from.
constexpr uint8_t kIdentifyLun0 = 0x80;
/// The READ (10) command.
constexpr uint8_t kReadTen = 0x28;
/// The WRITE (10) command.
constexpr uint8_t kWriteTen = 0x2A;
/// The REQUEST SENSE command.
constexpr uint8_t kRequestSense = 0x03;
/// The allocation length REQUEST SENSE is asked for: `22`, what scsi.c limits it to.
constexpr uint8_t kRequestSenseLength = 22;
/// The length of a command descriptor block for READ (10): `10`.
constexpr std::size_t kReadTenLength = 10;
/// The byte of the READ (10) block that holds the block's least significant byte: `5`.
constexpr std::size_t kLbaLowByte = 5;
/// The byte of the READ (10) block that holds the transfer length's least significant byte: `8`.
constexpr std::size_t kLengthLowByte = 8;
/// The block that is read: `3`.
constexpr uint8_t kFailedBlock = 3;
/// The number of blocks each READ (10) asks for: `1`.
constexpr uint8_t kOneBlock = 1;
/// The bytes in one block of the test disk: `512`.
constexpr int64_t kBlockBytes = 512;
/// The blocks on the test disk: `64`.
constexpr int64_t kDiskBlocks = 64;
/// The GOOD status byte: `0x00`.
constexpr uint8_t kStatusGood = 0x00;
/// The CHECK CONDITION status byte: `0x02`.
constexpr uint8_t kStatusCheckCondition = 0x02;
/// The additional sense code of a write error: `0x0C`.
constexpr uint8_t kSenseWriteError = 0x0C;
/// The sense key of a medium error: `0x03`.
constexpr uint8_t kSenseMediumError = 0x03;
/// The additional sense code of an unrecovered read error: `0x11`.
constexpr uint8_t kSenseUnrecoveredRead = 0x11;
/// The byte of REQUEST SENSE's data that holds the sense key: `2`.
constexpr std::size_t kSenseKeyByte = 2;
/// The byte of REQUEST SENSE's data that holds the additional sense code: `12`.
constexpr std::size_t kSenseCodeByte = 12;
/// The last of REQUEST SENSE's four information bytes: `6`.
constexpr std::size_t kSenseInfoLastByte = 6;
/// The write-step begins so far.
std::size_t s_ScsiWriteBegins = 0;
/// The write-step ends so far.
std::size_t s_ScsiWriteEnds = 0;

}  // namespace

extern "C" {

/** Marks the beginning of a SCSI write in this test. */
void host_scsi_write_begin(void) { ++s_ScsiWriteBegins; }

/** Marks the end of a SCSI write in this test. */
void host_scsi_write_end(void) { ++s_ScsiWriteEnds; }

}  // extern "C"

namespace {

/**
 * @brief Reads one block at `kFailedBlock` with READ (10), leaving the disk selected.
 */
void ReadFailedBlockCommand() {
  uint8_t cdb[kReadTenLength] = {kReadTen, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  cdb[kLbaLowByte] = kFailedBlock;
  cdb[kLengthLowByte] = kOneBlock;
  SCSIdisk_Receive_Command(cdb, kIdentifyLun0);
}

/**
 * @brief Sends WRITE (10) for one block at `kFailedBlock`; the caller sends the block's data.
 */
void WriteBlockCommand() {
  uint8_t cdb[kReadTenLength] = {kWriteTen, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  cdb[kLbaLowByte] = kFailedBlock;
  cdb[kLengthLowByte] = kOneBlock;
  SCSIdisk_Receive_Command(cdb, kIdentifyLun0);
}

/**
 * @brief Sends REQUEST SENSE, which fills `scsi_buffer` with the sense data.
 */
void RequestSenseCommand() {
  uint8_t cdb[6] = {kRequestSense, 0, 0, 0, kRequestSenseLength, 0};
  SCSIdisk_Receive_Command(cdb, kIdentifyLun0);
}

/**
 * @brief A block that cannot be read ends in CHECK CONDITION with a medium error at that block.
 */
void TestFailedReadIsCheckCondition() {
  const char *name = "failed read";
  prvsly_test_attach_hard_disk(kTarget, kDiskBlocks * kBlockBytes);
  prvsly_test_fail_reads(true);
  Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the disk is selected");
  ReadFailedBlockCommand();
  Check(SCSIbus.phase == PHASE_ST, name, "the command goes to the status phase, with no data");
  Check(SCSIdisk_Send_Status() == kStatusCheckCondition, name, "its status is CHECK CONDITION, not GOOD");
  RequestSenseCommand();
  Check(scsi_buffer.data[kSenseKeyByte] == kSenseMediumError, name, "REQUEST SENSE names a medium error");
  Check(scsi_buffer.data[kSenseCodeByte] == kSenseUnrecoveredRead, name,
        "with the unrecovered read error as additional sense code");
  Check(scsi_buffer.data[kSenseInfoLastByte] == kFailedBlock, name, "and the failed block in its information bytes");
}

/**
 * @brief A block that cannot be written ends in CHECK CONDITION with a write error at that block.
 */
void TestFailedWriteIsCheckCondition() {
  const char *name = "failed write";
  prvsly_test_attach_hard_disk(kTarget, kDiskBlocks * kBlockBytes);
  prvsly_test_fail_writes(true);
  const std::size_t begins_before = s_ScsiWriteBegins;
  const std::size_t ends_before = s_ScsiWriteEnds;
  Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the disk is selected");
  WriteBlockCommand();
  Check(SCSIbus.phase == PHASE_DO, name, "the command takes the block's data");
  for (int64_t sent = 0; sent < kBlockBytes; sent++) {
    SCSIdisk_Receive_Data(0);
  }
  Check(SCSIbus.phase == PHASE_ST, name, "after the block, the status phase follows");
  Check(SCSIdisk_Send_Status() == kStatusCheckCondition, name, "its status is CHECK CONDITION, not GOOD");
  Check(s_ScsiWriteBegins == begins_before + 1 && s_ScsiWriteEnds == ends_before + 1, name,
        "the failed write is one complete profiler step");
  RequestSenseCommand();
  Check(scsi_buffer.data[kSenseKeyByte] == kSenseMediumError, name, "REQUEST SENSE names a medium error");
  Check(scsi_buffer.data[kSenseCodeByte] == kSenseWriteError, name, "with the write error as additional sense code");
  Check(scsi_buffer.data[kSenseInfoLastByte] == kFailedBlock, name, "and the failed block in its information bytes");
}

/** @brief Reading one sector reports one activity event. */
void TestReadReportsActivity() {
  const char *name = "read activity";
  prvsly_test_attach_hard_disk(kTarget, kDiskBlocks * kBlockBytes);
  prvsly_test_fail_reads(false);
  prvsly_test_reset_scsi_activity();
  Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the disk is selected");
  ReadFailedBlockCommand();
  Check(prvsly_test_scsi_activity_count() == 1, name, "the sector read reports activity once");
}

/** @brief Writing one sector reports one activity event once its data arrives. */
void TestWriteReportsActivity() {
  const char *name = "write activity";
  prvsly_test_attach_hard_disk(kTarget, kDiskBlocks * kBlockBytes);
  prvsly_test_fail_writes(false);
  prvsly_test_reset_scsi_activity();
  Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the disk is selected");
  WriteBlockCommand();
  Check(prvsly_test_scsi_activity_count() == 0, name, "the command alone reports no sector write");
  for (int64_t sent = 0; sent < kBlockBytes; sent++) {
    SCSIdisk_Receive_Data(0);
  }
  Check(prvsly_test_scsi_activity_count() == 1, name, "the completed sector write reports activity once");
}

/** @brief A non-data command does not report disk activity. */
void TestRequestSenseDoesNotReportActivity() {
  const char *name = "non-data command activity";
  prvsly_test_attach_hard_disk(kTarget, kDiskBlocks * kBlockBytes);
  prvsly_test_reset_scsi_activity();
  Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the disk is selected");
  RequestSenseCommand();
  Check(prvsly_test_scsi_activity_count() == 0, name, "REQUEST SENSE leaves the count at zero");
}

/**
 * @brief A block that writes fine ends in GOOD and completes its profiler step.
 */
void TestGoodWriteIsGood() {
  const char *name = "good write";
  prvsly_test_fail_writes(false);
  const std::size_t begins_before = s_ScsiWriteBegins;
  const std::size_t ends_before = s_ScsiWriteEnds;
  Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the disk is selected");
  WriteBlockCommand();
  Check(SCSIbus.phase == PHASE_DO, name, "the command takes the block's data");
  for (int64_t sent = 0; sent < kBlockBytes; sent++) {
    SCSIdisk_Receive_Data(0);
  }
  Check(SCSIbus.phase == PHASE_ST, name, "after the block, the status phase follows");
  Check(SCSIdisk_Send_Status() == kStatusGood, name, "and its status is GOOD");
  Check(s_ScsiWriteBegins == begins_before + 1 && s_ScsiWriteEnds == ends_before + 1, name,
        "the successful write is one complete profiler step");
}

/**
 * @brief A block that reads fine still ends in GOOD after its data has been sent.
 */
void TestGoodReadIsGood() {
  const char *name = "good read";
  prvsly_test_fail_reads(false);
  Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the disk is selected");
  ReadFailedBlockCommand();
  Check(SCSIbus.phase == PHASE_DI, name, "the data goes to the data-in phase");
  for (int64_t sent = 0; sent < kBlockBytes; sent++) {
    static_cast<void>(SCSIdisk_Send_Data());
  }
  Check(SCSIbus.phase == PHASE_ST, name, "after the block's bytes, the status phase follows");
  Check(SCSIdisk_Send_Status() == kStatusGood, name, "and its status is GOOD");
}

}  // namespace

int main() {
  TestFailedReadIsCheckCondition();
  TestFailedWriteIsCheckCondition();
  TestGoodWriteIsGood();
  TestReadReportsActivity();
  TestWriteReportsActivity();
  TestRequestSenseDoesNotReportActivity();
  TestGoodReadIsGood();
  return prvsly::test::Finish();
}
