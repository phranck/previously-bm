//
// scsi_read_error_test.cpp
//
// Tests the NeXT's SCSI disk with the patches in patches/previous/ applied to
// third_party/previous/src/scsi.c. Failed reads and writes report CHECK
// CONDITION with their sense codes and blocks. Each block reports activity and
// each write forms one profiler step. A 17-block transfer uses one 16-block
// file operation and one final operation, with every byte preserved in both
// directions. First, middle and last block failures preserve the preceding
// blocks. Tests also cover shadow boundaries, target changes and interrupted
// writes. A non-data command reports no disk activity.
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
void prvsly_test_fail_read_block(int64_t block);
void prvsly_test_fail_write_block(int64_t block);
void prvsly_test_shadow_writes(bool enabled);
void prvsly_test_attach_hard_disk(uint8_t target, int64_t size);
void prvsly_test_reset_scsi_activity(void);
unsigned prvsly_test_scsi_activity_count(void);
unsigned prvsly_test_file_read_count(void);
unsigned prvsly_test_file_write_count(void);
unsigned prvsly_test_file_close_count(void);
}

namespace {

using prvsly::test::Check;

/// The SCSI initiator's ID the test selects the disk from: `7`.
constexpr uint8_t kInitiator = 7;
/// The disk's target ID: `0`.
constexpr uint8_t kTarget = 0;
/// A second disk's target ID: `1`.
constexpr uint8_t kOtherTarget = 1;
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
/// The number of blocks each single-block READ (10) or WRITE (10) asks for: `1`.
constexpr uint8_t kOneBlock = 1;
/// The first block of a transfer that crosses the 16-block batch boundary: `5`.
constexpr uint8_t kFirstBatchBlock = 5;
/// The blocks in that transfer: `17`, one full batch and one final block.
constexpr uint8_t kBatchBlocks = 17;
/// The blocks in each error-injection command: `4`.
constexpr uint8_t kErrorBatchBlocks = 4;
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
 * @brief Reads consecutive blocks with READ (10), leaving the disk selected.
 * @param first The first block's number.
 * @param blocks How many blocks to read.
 */
void ReadBlocksCommand(uint8_t first, uint8_t blocks) {
  uint8_t cdb[kReadTenLength] = {kReadTen, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  cdb[kLbaLowByte] = first;
  cdb[kLengthLowByte] = blocks;
  SCSIdisk_Receive_Command(cdb, kIdentifyLun0);
}

/** @brief Reads one block at `kFailedBlock` with READ (10), leaving the disk selected. */
void ReadFailedBlockCommand() { ReadBlocksCommand(kFailedBlock, kOneBlock); }

/**
 * @brief Sends WRITE (10) for consecutive blocks; the caller sends their data.
 * @param first The first block's number.
 * @param blocks How many blocks to write.
 */
void WriteBlocksCommand(uint8_t first, uint8_t blocks) {
  uint8_t cdb[kReadTenLength] = {kWriteTen, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  cdb[kLbaLowByte] = first;
  cdb[kLengthLowByte] = blocks;
  SCSIdisk_Receive_Command(cdb, kIdentifyLun0);
}

/** @brief Sends WRITE (10) for one block at `kFailedBlock`; the caller sends the block's data. */
void WriteBlockCommand() { WriteBlocksCommand(kFailedBlock, kOneBlock); }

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

/** @brief A 17-block read uses one 16-block file transfer and one final transfer. */
void TestContiguousReadsUseBatches() {
  const char *name = "batched reads";
  prvsly_test_attach_hard_disk(kTarget, kDiskBlocks * kBlockBytes);
  prvsly_test_fail_reads(false);
  Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the disk is selected");
  prvsly_test_reset_scsi_activity();
  const unsigned reads_before = prvsly_test_file_read_count();
  ReadBlocksCommand(kFirstBatchBlock, kBatchBlocks);
  Check(SCSIbus.phase == PHASE_DI, name, "the command takes data-in phase");
  if (SCSIbus.phase != PHASE_DI) {
    return;
  }
  bool matches = true;
  for (uint8_t block = 0; block < kBatchBlocks; block++) {
    const uint8_t expected = static_cast<uint8_t>(kFirstBatchBlock + block);
    for (int64_t sent = 0; sent < kBlockBytes; sent++) {
      matches = (SCSIdisk_Send_Data() == expected) && matches;
    }
  }
  Check(matches, name, "every block keeps its own bytes across both transfers");
  Check(SCSIbus.phase == PHASE_ST, name, "the final block ends in status phase");
  Check(prvsly_test_file_read_count() == reads_before + 2, name, "17 blocks cost exactly two file reads");
  Check(prvsly_test_scsi_activity_count() == kBatchBlocks, name, "each block reports one activity event");
}

/** @brief A 17-block write uses two file transfers and all its bytes read back. */
void TestContiguousWritesUseBatches() {
  const char *name = "batched writes";
  prvsly_test_attach_hard_disk(kTarget, kDiskBlocks * kBlockBytes);
  prvsly_test_fail_writes(false);
  prvsly_test_fail_reads(false);
  Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the disk is selected");
  prvsly_test_reset_scsi_activity();
  const unsigned writes_before = prvsly_test_file_write_count();
  const std::size_t begins_before = s_ScsiWriteBegins;
  const std::size_t ends_before = s_ScsiWriteEnds;
  WriteBlocksCommand(kFirstBatchBlock, kBatchBlocks);
  for (uint8_t block = 0; block < kBatchBlocks; block++) {
    const uint8_t written = static_cast<uint8_t>(0x80U + block);
    for (int64_t sent = 0; sent < kBlockBytes; sent++) {
      SCSIdisk_Receive_Data(written);
    }
  }
  Check(SCSIbus.phase == PHASE_ST, name, "the final block ends in status phase");
  Check(SCSIdisk_Send_Status() == kStatusGood, name, "and its status is GOOD");
  Check(prvsly_test_file_write_count() == writes_before + 2, name, "17 blocks cost exactly two file writes");
  Check(prvsly_test_scsi_activity_count() == kBatchBlocks, name, "each block reports one activity event");
  Check(s_ScsiWriteBegins == begins_before + kBatchBlocks && s_ScsiWriteEnds == ends_before + kBatchBlocks, name,
        "each block has one complete profiler step");
  ReadBlocksCommand(kFirstBatchBlock, kBatchBlocks);
  Check(SCSIbus.phase == PHASE_DI, name, "the written blocks can be read back");
  if (SCSIbus.phase != PHASE_DI) {
    return;
  }
  bool matches = true;
  for (uint8_t block = 0; block < kBatchBlocks; block++) {
    const uint8_t expected = static_cast<uint8_t>(0x80U + block);
    for (int64_t sent = 0; sent < kBlockBytes; sent++) {
      matches = (SCSIdisk_Send_Data() == expected) && matches;
    }
  }
  Check(matches, name, "every readback contains the bytes written to that block");
}

/** @brief A new command flushes a block left by an interrupted multi-block write. */
void TestInterruptedWriteFlushesAtNextCommand() {
  const char *name = "interrupted write command";
  prvsly_test_attach_hard_disk(kTarget, kDiskBlocks * kBlockBytes);
  prvsly_test_fail_writes(false);
  prvsly_test_fail_reads(false);
  Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the disk is selected");
  const unsigned writes_before = prvsly_test_file_write_count();
  WriteBlocksCommand(kFirstBatchBlock, 2);
  for (int64_t sent = 0; sent < kBlockBytes; sent++) {
    SCSIdisk_Receive_Data(0xA5);
  }
  Check(SCSIbus.phase == PHASE_DO, name, "the guest leaves the second block unsent");
  RequestSenseCommand();
  Check(prvsly_test_file_write_count() == writes_before + 1, name, "the next command flushes the received block");
  ReadBlocksCommand(kFirstBatchBlock, kOneBlock);
  bool matches = true;
  for (int64_t sent = 0; sent < kBlockBytes; sent++) {
    matches = (SCSIdisk_Send_Data() == 0xA5) && matches;
  }
  Check(matches, name, "and its bytes are on the image");
}

/** @brief Ejecting a disk flushes a block left by an interrupted multi-block write. */
void TestInterruptedWriteFlushesAtEject() {
  const char *name = "interrupted write eject";
  prvsly_test_attach_hard_disk(kTarget, kDiskBlocks * kBlockBytes);
  prvsly_test_fail_writes(false);
  Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the disk is selected");
  const unsigned writes_before = prvsly_test_file_write_count();
  WriteBlocksCommand(kFirstBatchBlock, 2);
  for (int64_t sent = 0; sent < kBlockBytes; sent++) {
    SCSIdisk_Receive_Data(0x5A);
  }
  Check(SCSIbus.phase == PHASE_DO, name, "the guest leaves the second block unsent");
  SCSI_Eject(kTarget);
  Check(prvsly_test_file_write_count() == writes_before + 1, name, "ejecting the disk flushes the received block");
}

/**
 * @brief Checks the current target's sense data after REQUEST SENSE.
 * @param name The test's name.
 * @param code The expected additional sense code.
 * @param block The expected block in the information bytes.
 */
void CheckSense(const char *name, uint8_t code, uint8_t block) {
  RequestSenseCommand();
  Check(scsi_buffer.data[kSenseKeyByte] == kSenseMediumError, name, "REQUEST SENSE names a medium error");
  Check(scsi_buffer.data[kSenseCodeByte] == code, name, "and the expected additional sense code");
  Check(scsi_buffer.data[kSenseInfoLastByte] == block, name, "with the failing block in its information bytes");
}

/** @brief A failed batch read delivers every preceding block and reports the first failure. */
void TestBatchReadFailuresPreservePrefix() {
  const char *name = "batched read errors";
  const uint8_t failures[] = {0, 2, 3};
  for (const uint8_t failure : failures) {
    prvsly_test_attach_hard_disk(kTarget, kDiskBlocks * kBlockBytes);
    prvsly_test_fail_read_block(kFirstBatchBlock + failure);
    prvsly_test_reset_scsi_activity();
    Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the disk is selected");
    ReadBlocksCommand(kFirstBatchBlock, kErrorBatchBlocks);
    uint8_t delivered = 0;
    bool matches = true;
    while (delivered < kErrorBatchBlocks && SCSIbus.phase == PHASE_DI) {
      const uint8_t expected = static_cast<uint8_t>(kFirstBatchBlock + delivered);
      for (int64_t sent = 0; sent < kBlockBytes; sent++) {
        matches = (SCSIdisk_Send_Data() == expected) && matches;
      }
      delivered++;
    }
    Check(delivered == failure, name, "exactly the blocks before the failure reach the guest");
    Check(matches, name, "and each of them keeps its bytes");
    Check(SCSIbus.phase == PHASE_ST, name, "the failing block ends in status phase");
    Check(SCSIdisk_Send_Status() == kStatusCheckCondition, name, "with CHECK CONDITION");
    Check(prvsly_test_scsi_activity_count() == static_cast<unsigned>(failure) + 1U, name,
          "activity stops after the failing block");
    CheckSense(name, kSenseUnrecoveredRead, kFirstBatchBlock + failure);
  }
}

/** @brief A failed batch write keeps the preceding writes and reports the first failure. */
void TestBatchWriteFailuresPreservePrefix() {
  const char *name = "batched write errors";
  const uint8_t failures[] = {0, 2, 3};
  for (const uint8_t failure : failures) {
    prvsly_test_attach_hard_disk(kTarget, kDiskBlocks * kBlockBytes);
    prvsly_test_fail_write_block(kFirstBatchBlock + failure);
    prvsly_test_reset_scsi_activity();
    Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the disk is selected");
    const std::size_t begins_before = s_ScsiWriteBegins;
    const std::size_t ends_before = s_ScsiWriteEnds;
    WriteBlocksCommand(kFirstBatchBlock, kErrorBatchBlocks);
    for (uint8_t block = 0; block < kErrorBatchBlocks && SCSIbus.phase == PHASE_DO; block++) {
      const uint8_t written = static_cast<uint8_t>(0x80U + block);
      for (int64_t sent = 0; sent < kBlockBytes; sent++) {
        SCSIdisk_Receive_Data(written);
      }
    }
    Check(SCSIbus.phase == PHASE_ST, name, "the failing block ends in status phase");
    Check(SCSIdisk_Send_Status() == kStatusCheckCondition, name, "with CHECK CONDITION");
    Check(prvsly_test_scsi_activity_count() == static_cast<unsigned>(failure) + 1U, name,
          "activity stops after the failing block");
    Check(s_ScsiWriteBegins == begins_before + kErrorBatchBlocks && s_ScsiWriteEnds == ends_before + kErrorBatchBlocks,
          name, "all received blocks have balanced profiler steps");
    CheckSense(name, kSenseWriteError, kFirstBatchBlock + failure);
    prvsly_test_fail_write_block(-1);
    ReadBlocksCommand(kFirstBatchBlock, kErrorBatchBlocks);
    Check(SCSIbus.phase == PHASE_DI, name, "the image can be read after the error");
    if (SCSIbus.phase != PHASE_DI) {
      return;
    }
    bool matches = true;
    for (uint8_t block = 0; block < kErrorBatchBlocks; block++) {
      const uint8_t expected = static_cast<uint8_t>(block < failure ? 0x80U + block : kFirstBatchBlock + block);
      for (int64_t sent = 0; sent < kBlockBytes; sent++) {
        matches = (SCSIdisk_Send_Data() == expected) && matches;
      }
    }
    Check(matches, name, "only the blocks before the failure changed on the image");
  }
}

/** @brief A failed pending write never makes a newly selected target return stale status. */
void TestInterruptedWriteFailureAcrossTargets() {
  const char *name = "cross-target write error";
  prvsly_test_attach_hard_disk(kTarget, kDiskBlocks * kBlockBytes);
  prvsly_test_attach_hard_disk(kOtherTarget, kDiskBlocks * kBlockBytes);
  Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the first disk is selected");
  WriteBlocksCommand(kFirstBatchBlock, 2);
  for (int64_t sent = 0; sent < kBlockBytes; sent++) {
    SCSIdisk_Receive_Data(0xA5);
  }
  prvsly_test_fail_write_block(kFirstBatchBlock);
  Check(!SCSIdisk_Select(kInitiator, kOtherTarget), name, "the second disk is selected");
  RequestSenseCommand();
  Check(SCSIbus.phase == PHASE_DI, name, "the second target's REQUEST SENSE runs normally");
  Check(scsi_buffer.data[kSenseKeyByte] == 0, name, "and has no error of the first target");
  Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the first disk can be selected again");
  CheckSense(name, kSenseWriteError, kFirstBatchBlock);
}

/** @brief An eject completes its close even when its pending write fails. */
void TestFailedEjectClosesImage() {
  const char *name = "failed eject write";
  prvsly_test_attach_hard_disk(kTarget, kDiskBlocks * kBlockBytes);
  Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the disk is selected");
  WriteBlocksCommand(kFirstBatchBlock, 2);
  for (int64_t sent = 0; sent < kBlockBytes; sent++) {
    SCSIdisk_Receive_Data(0x5A);
  }
  prvsly_test_fail_write_block(kFirstBatchBlock);
  const unsigned closes_before = prvsly_test_file_close_count();
  SCSI_Eject(kTarget);
  Check(prvsly_test_file_close_count() == closes_before + 1, name, "the failed flush still closes the image");
  CheckSense(name, kSenseWriteError, kFirstBatchBlock);
}

/** @brief Read batches stop at a shadowed block and resume with the following file-backed block. */
void TestReadBatchStopsAtShadowBlock() {
  const char *name = "shadow read boundary";
  prvsly_test_attach_hard_disk(kTarget, kDiskBlocks * kBlockBytes);
  Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the disk is selected");
  prvsly_test_shadow_writes(true);
  for (int copy = 0; copy < 2; copy++) {
    WriteBlocksCommand(kFirstBatchBlock + 1, kOneBlock);
    for (int64_t sent = 0; sent < kBlockBytes; sent++) {
      SCSIdisk_Receive_Data(0xCC);
    }
  }
  prvsly_test_shadow_writes(false);
  const unsigned reads_before = prvsly_test_file_read_count();
  ReadBlocksCommand(kFirstBatchBlock, 3);
  const uint8_t expected[] = {kFirstBatchBlock, 0xCC, static_cast<uint8_t>(kFirstBatchBlock + 2)};
  bool matches = true;
  for (const uint8_t value : expected) {
    Check(SCSIbus.phase == PHASE_DI, name, "the next block is in data-in phase");
    if (SCSIbus.phase != PHASE_DI) {
      return;
    }
    for (int64_t sent = 0; sent < kBlockBytes; sent++) {
      matches = (SCSIdisk_Send_Data() == value) && matches;
    }
  }
  Check(matches, name, "file, shadow and following file blocks keep their own bytes");
  Check(prvsly_test_file_read_count() == reads_before + 2, name, "only the two file-backed blocks reach File_Read");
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
  TestContiguousReadsUseBatches();
  TestContiguousWritesUseBatches();
  TestInterruptedWriteFlushesAtNextCommand();
  TestInterruptedWriteFlushesAtEject();
  TestBatchReadFailuresPreservePrefix();
  TestBatchWriteFailuresPreservePrefix();
  TestInterruptedWriteFailureAcrossTargets();
  TestFailedEjectClosesImage();
  TestReadBatchStopsAtShadowBlock();
  return prvsly::test::Finish();
}
