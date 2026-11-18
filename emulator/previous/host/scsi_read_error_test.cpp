//
// scsi_read_error_test.cpp
//
// Tests what the NeXT's SCSI disk reports when the image file cannot be read
// (third_party/previous/src/scsi.c, with the patches in patches/previous/
// applied): a read that fails ends in CHECK CONDITION with a medium error,
// the unrecovered read error code and the block in REQUEST SENSE's
// information bytes, and a read that succeeds stays GOOD. Writes also check
// that each attempt forms one profiler step. Sector reads and writes each
// report activity once, while a non-data command reports none. The blocks of
// a write command reach the image file in one write, or in runs that follow
// each other where they do not fit in `SCSI_GATHER_BYTES`
// (patches/previous/scsi_write_whole_command.diff), and blocks a command
// leaves unfinished are written before the next command and before their
// disk is ejected. The blocks of a read command come from one read of the
// image's unbuffered stream, or from runs that follow each other where they
// do not fit in `SCSI_READ_RUN_BYTES`
// (patches/previous/scsi_read_whole_command.diff).
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>

extern "C" {
#include <scsi.h>

void prvsly_test_fail_reads(bool fail);
void prvsly_test_fail_writes(bool fail);
void prvsly_test_attach_hard_disk(uint8_t target, int64_t size);
void prvsly_test_reset_scsi_activity(void);
unsigned prvsly_test_scsi_activity_count(void);
void prvsly_test_reset_calls(bool writes);
unsigned prvsly_test_call_count(bool writes);
int64_t prvsly_test_call_offset(bool writes, unsigned index);
uint32_t prvsly_test_call_size(bool writes, unsigned index);
uint8_t prvsly_test_pattern_byte(int64_t block);
int prvsly_test_image_buffering(void);
uint8_t prvsly_test_written_byte(int64_t offset);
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
/// The sense key of an illegal request: `0x05`.
constexpr uint8_t kSenseIllegalRequest = 0x05;
/// The additional sense code of a block beyond the disk's end: `0x21`.
constexpr uint8_t kSenseInvalidBlock = 0x21;
/// The WRITE (6) command.
constexpr uint8_t kWriteSix = 0x0A;
/// The TEST UNIT READY command.
constexpr uint8_t kTestUnitReady = 0x00;
/// The length of WRITE (6), TEST UNIT READY and REQUEST SENSE: `6`.
constexpr std::size_t kSixByteLength = 6;
/// The byte of WRITE (6) that holds the block's least significant byte: `3`.
constexpr std::size_t kSixLbaLowByte = 3;
/// The byte of WRITE (6) that holds the transfer length: `4`.
constexpr std::size_t kSixLengthByte = 4;
/// The transfer length with which a WRITE (6) asks for `kMostSixBlocks`: `0`.
constexpr uint8_t kSixLengthOfMost = 0;
/// The blocks a WRITE (6) with a transfer length of `0` asks for: `256`, the most it can.
constexpr uint32_t kMostSixBlocks = 256;
/// The blocks a typical write command of NeXTSTEP sends: `16`.
constexpr uint32_t kCommandBlocks = 16;
/// Where the command of `kCommandBlocks` begins: block `8`.
constexpr uint32_t kCommandStart = 8;
/// Where the command that fails begins: block `5`.
constexpr uint32_t kFailedRunStart = 5;
/// The blocks an unfinished command sends before it ends: `3`.
constexpr uint32_t kUnfinishedBlocks = 3;
/// Where the unfinished command begins: block `20`.
constexpr uint32_t kUnfinishedStart = 20;
/// The blocks of the command that runs over the disk's end: `4`, of which the
/// first `kBlocksBeforeTheEnd` lie on the disk.
constexpr uint32_t kOverEndBlocks = 4;
/// The blocks of that command that lie on the disk: `2`.
constexpr uint32_t kBlocksBeforeTheEnd = 2;
/// Where the longest command begins: block `1`.
constexpr uint32_t kLongStart = 1;
/// The blocks on the disk of the longest command: `512`, room for `kMostSixBlocks`.
constexpr int64_t kLargeDiskBlocks = 512;
/// The calls of `File_Write()`, as the stand-ins' call records name them.
constexpr bool kWrites = true;
/// The calls of `File_Read()`, as the stand-ins' call records name them.
constexpr bool kReads = false;
/// The READ (6) command.
constexpr uint8_t kReadSix = 0x08;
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
 * @brief Sends READ (10) or WRITE (10) for some blocks; the caller takes or sends their data.
 * @param opcode `kReadTen` or `kWriteTen`.
 * @param first The first block, below `256`.
 * @param blocks How many blocks, from `1` to `255`.
 */
void TenCommand(uint8_t opcode, uint32_t first, uint32_t blocks) {
  uint8_t cdb[kReadTenLength] = {opcode, 0, 0, 0, 0, 0, 0, 0, 0, 0};
  cdb[kLbaLowByte] = static_cast<uint8_t>(first);
  cdb[kLengthLowByte] = static_cast<uint8_t>(blocks);
  SCSIdisk_Receive_Command(cdb, kIdentifyLun0);
}

/**
 * @brief Sends READ (6) or WRITE (6) for `kMostSixBlocks`, the most one can ask for.
 * @param opcode `kReadSix` or `kWriteSix`.
 * @param first The first block, below `256`.
 */
void LongestSixCommand(uint8_t opcode, uint32_t first) {
  uint8_t cdb[kSixByteLength] = {opcode, 0, 0, 0, 0, 0};
  cdb[kSixLbaLowByte] = static_cast<uint8_t>(first);
  cdb[kSixLengthByte] = kSixLengthOfMost;
  SCSIdisk_Receive_Command(cdb, kIdentifyLun0);
}

/**
 * @brief Reads one block at `kFailedBlock` with READ (10), leaving the disk selected.
 */
void ReadFailedBlockCommand() { TenCommand(kReadTen, kFailedBlock, kOneBlock); }

/**
 * @brief Sends WRITE (10) for some blocks; the caller sends their data.
 * @param first The first block, below `256`.
 * @param blocks How many blocks, from `1` to `255`.
 */
void WriteCommand(uint32_t first, uint32_t blocks) { TenCommand(kWriteTen, first, blocks); }

/**
 * @brief Sends WRITE (10) for one block at `kFailedBlock`; the caller sends the block's data.
 */
void WriteBlockCommand() { WriteCommand(kFailedBlock, kOneBlock); }

/**
 * @brief Sends REQUEST SENSE, which fills `scsi_buffer` with the sense data.
 */
void RequestSenseCommand() {
  uint8_t cdb[kSixByteLength] = {kRequestSense, 0, 0, 0, kRequestSenseLength, 0};
  SCSIdisk_Receive_Command(cdb, kIdentifyLun0);
}

/**
 * @brief Sends TEST UNIT READY, a command without data.
 */
void TestUnitReadyCommand() {
  uint8_t cdb[kSixByteLength] = {kTestUnitReady, 0, 0, 0, 0, 0};
  SCSIdisk_Receive_Command(cdb, kIdentifyLun0);
}

/**
 * @brief The byte all bytes of a block are sent as and read as: the stand-ins' pattern.
 * @param block The block's number.
 * @return `prvsly_test_pattern_byte()` of it, never `0`.
 */
uint8_t BlockByte(uint32_t block) { return prvsly_test_pattern_byte(block); }

/**
 * @brief Sends the data of blocks, each block's bytes `BlockByte()` of its number.
 * @param first The first block's number.
 * @param blocks How many blocks.
 */
void SendBlocks(uint32_t first, uint32_t blocks) {
  for (uint32_t block = first; block < first + blocks; block++) {
    for (int64_t sent = 0; sent < kBlockBytes; sent++) {
      SCSIdisk_Receive_Data(BlockByte(block));
    }
  }
}

/**
 * @brief Takes the data of blocks from a read command and checks it against the pattern.
 * @param first The first block's number.
 * @param blocks How many blocks.
 * @return `true` where every byte of each block is `BlockByte()` of its number.
 */
bool ReceivedAsRead(uint32_t first, uint32_t blocks) {
  bool same = true;
  for (uint32_t block = first; block < first + blocks; block++) {
    for (int64_t received = 0; received < kBlockBytes; received++) {
      same = SCSIdisk_Send_Data() == BlockByte(block) && same;
    }
  }
  return same;
}

/**
 * @brief Whether the image holds blocks as `SendBlocks()` sent them.
 * @param first The first block's number.
 * @param blocks How many blocks.
 * @return `true` where the first and the last byte of each block are `BlockByte()` of its number.
 */
bool WrittenAsSent(uint32_t first, uint32_t blocks) {
  for (uint32_t block = first; block < first + blocks; block++) {
    const int64_t start = static_cast<int64_t>(block) * kBlockBytes;
    if (prvsly_test_written_byte(start) != BlockByte(block) ||
        prvsly_test_written_byte(start + kBlockBytes - 1) != BlockByte(block)) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Whether a call of `File_Read()` or of `File_Write()` took exactly a run of blocks.
 * @param writes `kWrites` or `kReads`.
 * @param index The call's number since the last reset, from `0`.
 * @param first The run's first block.
 * @param blocks How many blocks the run has.
 * @return `true` where the call began at the run's first block and took all of its blocks.
 */
bool CalledRun(bool writes, unsigned index, uint32_t first, uint32_t blocks) {
  return prvsly_test_call_offset(writes, index) == static_cast<int64_t>(first) * kBlockBytes &&
         static_cast<int64_t>(prvsly_test_call_size(writes, index)) == static_cast<int64_t>(blocks) * kBlockBytes;
}

/**
 * @brief Whether the calls of `File_Read()` or of `File_Write()` since the
 *        last reset take a run of blocks in fewer calls than blocks, each
 *        call beginning where the one before ended.
 * @param writes `kWrites` or `kReads`.
 * @param first The run's first block.
 * @param blocks How many blocks the run has.
 * @return `true` where they do, together taking all of its blocks and no more.
 */
bool CalledInRuns(bool writes, uint32_t first, uint32_t blocks) {
  const unsigned calls = prvsly_test_call_count(writes);
  int64_t next = static_cast<int64_t>(first) * kBlockBytes;
  for (unsigned index = 0; index < calls; index++) {
    next = prvsly_test_call_offset(writes, index) == next ? next + prvsly_test_call_size(writes, index) : -1;
  }
  return calls > 0 && calls < blocks && next == static_cast<int64_t>(first + blocks) * kBlockBytes;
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

/**
 * @brief The blocks of a write command reach the image in one write, once its last block has come.
 */
void TestACommandIsOneWrite() {
  const char *name = "one write per command";
  prvsly_test_attach_hard_disk(kTarget, kDiskBlocks * kBlockBytes);
  prvsly_test_fail_writes(false);
  prvsly_test_reset_calls(kWrites);
  Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the disk is selected");
  WriteCommand(kCommandStart, kCommandBlocks);
  SendBlocks(kCommandStart, kCommandBlocks - 1);
  Check(prvsly_test_call_count(kWrites) == 0, name, "the blocks before the last are not written yet");
  SendBlocks(kCommandStart + kCommandBlocks - 1, 1);
  Check(prvsly_test_call_count(kWrites) == 1 && CalledRun(kWrites, 0, kCommandStart, kCommandBlocks), name,
        "the last block brings all of them in one write at the first");
  Check(WrittenAsSent(kCommandStart, kCommandBlocks), name, "with every block as it was sent");
  Check(SCSIbus.phase == PHASE_ST && SCSIdisk_Send_Status() == kStatusGood, name, "and the command ends GOOD");
}

/**
 * @brief The longest WRITE (6) reaches the image in fewer writes than blocks,
 *        whose runs follow each other and hold every block as it was sent.
 */
void TestALongCommandIsWrittenInRuns() {
  const char *name = "long command";
  prvsly_test_attach_hard_disk(kTarget, kLargeDiskBlocks * kBlockBytes);
  prvsly_test_fail_writes(false);
  prvsly_test_reset_calls(kWrites);
  Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the disk is selected");
  LongestSixCommand(kWriteSix, kLongStart);
  SendBlocks(kLongStart, kMostSixBlocks);
  Check(CalledInRuns(kWrites, kLongStart, kMostSixBlocks), name,
        "its blocks reach the image in fewer writes than blocks, each where the one before ended");
  Check(WrittenAsSent(kLongStart, kMostSixBlocks), name, "with every block as it was sent");
  Check(SCSIbus.phase == PHASE_ST && SCSIdisk_Send_Status() == kStatusGood, name, "and the command ends GOOD");
}

/**
 * @brief A run whose write fails ends its command in CHECK CONDITION with a
 *        write error at the run's first block, as any of its blocks may be the one that failed.
 */
void TestAFailedRunNamesItsFirstBlock() {
  const char *name = "failed run";
  prvsly_test_attach_hard_disk(kTarget, kDiskBlocks * kBlockBytes);
  prvsly_test_fail_writes(true);
  Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the disk is selected");
  WriteCommand(kFailedRunStart, kCommandBlocks);
  SendBlocks(kFailedRunStart, kCommandBlocks - 1);
  Check(SCSIbus.phase == PHASE_DO, name, "the blocks before the last are taken");
  SendBlocks(kFailedRunStart + kCommandBlocks - 1, 1);
  Check(SCSIbus.phase == PHASE_ST && SCSIdisk_Send_Status() == kStatusCheckCondition, name,
        "after the last block, the command ends in CHECK CONDITION");
  RequestSenseCommand();
  Check(scsi_buffer.data[kSenseKeyByte] == kSenseMediumError && scsi_buffer.data[kSenseCodeByte] == kSenseWriteError,
        name, "REQUEST SENSE names a write error");
  Check(static_cast<uint32_t>(scsi_buffer.data[kSenseInfoLastByte]) == kFailedRunStart, name, "at the run's first block");
  prvsly_test_fail_writes(false);
}

/**
 * @brief The blocks of a write command that ends before its last block are written before the next command.
 */
void TestAnUnfinishedCommandIsWrittenBeforeTheNext() {
  const char *name = "unfinished command";
  prvsly_test_attach_hard_disk(kTarget, kDiskBlocks * kBlockBytes);
  prvsly_test_fail_writes(false);
  prvsly_test_reset_calls(kWrites);
  Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the disk is selected");
  WriteCommand(kUnfinishedStart, kCommandBlocks);
  SendBlocks(kUnfinishedStart, kUnfinishedBlocks);
  Check(prvsly_test_call_count(kWrites) == 0, name, "the blocks of a command that goes on are not written yet");
  TestUnitReadyCommand();
  Check(prvsly_test_call_count(kWrites) == 1 && CalledRun(kWrites, 0, kUnfinishedStart, kUnfinishedBlocks), name,
        "the next command first writes the blocks sent so far, in one write");
  Check(WrittenAsSent(kUnfinishedStart, kUnfinishedBlocks), name, "as they were sent");
}

/**
 * @brief The blocks of a write command that has not ended are written before their disk is ejected.
 */
void TestEjectWritesTheBlocksSentSoFar() {
  const char *name = "eject";
  prvsly_test_attach_hard_disk(kTarget, kDiskBlocks * kBlockBytes);
  prvsly_test_fail_writes(false);
  prvsly_test_reset_calls(kWrites);
  Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the disk is selected");
  WriteCommand(kUnfinishedStart, kCommandBlocks);
  SendBlocks(kUnfinishedStart, kUnfinishedBlocks);
  SCSI_Eject(kTarget);
  Check(prvsly_test_call_count(kWrites) == 1 && CalledRun(kWrites, 0, kUnfinishedStart, kUnfinishedBlocks), name,
        "ejecting the disk writes the blocks sent so far, in one write");
  Check(WrittenAsSent(kUnfinishedStart, kUnfinishedBlocks), name, "as they were sent");
}

/**
 * @brief A write command that runs over the disk's end writes the blocks
 *        before the end, and ends in CHECK CONDITION at the first block beyond it.
 */
void TestBlocksBeforeTheEndAreWritten() {
  const char *name = "over the end";
  prvsly_test_attach_hard_disk(kTarget, kDiskBlocks * kBlockBytes);
  prvsly_test_fail_writes(false);
  prvsly_test_reset_calls(kWrites);
  const auto first = static_cast<uint32_t>(kDiskBlocks) - kBlocksBeforeTheEnd;
  Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the disk is selected");
  WriteCommand(first, kOverEndBlocks);
  SendBlocks(first, kBlocksBeforeTheEnd + 1);
  Check(prvsly_test_call_count(kWrites) == 1 && CalledRun(kWrites, 0, first, kBlocksBeforeTheEnd), name,
        "the blocks before the end are written in one write");
  Check(WrittenAsSent(first, kBlocksBeforeTheEnd), name, "as they were sent");
  Check(SCSIbus.phase == PHASE_ST && SCSIdisk_Send_Status() == kStatusCheckCondition, name,
        "the first block beyond the end ends the command in CHECK CONDITION");
  RequestSenseCommand();
  Check(scsi_buffer.data[kSenseKeyByte] == kSenseIllegalRequest && scsi_buffer.data[kSenseCodeByte] == kSenseInvalidBlock,
        name, "REQUEST SENSE names a block beyond the end");
  Check(scsi_buffer.data[kSenseInfoLastByte] == kDiskBlocks, name, "and that block");
}

/**
 * @brief Attaching a disk opens its image unbuffered, so a run of blocks reaches the file in one read or write.
 */
void TestTheImageIsUnbuffered() {
  const char *name = "unbuffered image";
  prvsly_test_attach_hard_disk(kTarget, kDiskBlocks * kBlockBytes);
  Check(prvsly_test_image_buffering() == _IONBF, name, "the image's stream is unbuffered");
}

/**
 * @brief The blocks of a read command come from one read of the image, made when the command arrives.
 */
void TestACommandIsOneRead() {
  const char *name = "one read per command";
  prvsly_test_attach_hard_disk(kTarget, kDiskBlocks * kBlockBytes);
  prvsly_test_fail_reads(false);
  prvsly_test_reset_calls(kReads);
  Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the disk is selected");
  TenCommand(kReadTen, kCommandStart, kCommandBlocks);
  Check(prvsly_test_call_count(kReads) == 1 && CalledRun(kReads, 0, kCommandStart, kCommandBlocks), name,
        "the command reads all of its blocks in one read at the first");
  Check(ReceivedAsRead(kCommandStart, kCommandBlocks), name, "every block is sent as the image holds it");
  Check(prvsly_test_call_count(kReads) == 1, name, "without a further read");
  Check(SCSIbus.phase == PHASE_ST && SCSIdisk_Send_Status() == kStatusGood, name, "and the command ends GOOD");
}

/**
 * @brief The longest READ (6) reads the image in fewer reads than blocks,
 *        whose runs follow each other, and sends every block as the image holds it.
 */
void TestALongReadIsReadInRuns() {
  const char *name = "long read";
  prvsly_test_attach_hard_disk(kTarget, kLargeDiskBlocks * kBlockBytes);
  prvsly_test_fail_reads(false);
  prvsly_test_reset_calls(kReads);
  Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the disk is selected");
  LongestSixCommand(kReadSix, kLongStart);
  Check(ReceivedAsRead(kLongStart, kMostSixBlocks), name, "every block is sent as the image holds it");
  Check(CalledInRuns(kReads, kLongStart, kMostSixBlocks), name,
        "from fewer reads than blocks, each where the one before ended");
  Check(SCSIbus.phase == PHASE_ST && SCSIdisk_Send_Status() == kStatusGood, name, "and the command ends GOOD");
}

/**
 * @brief A second read command for the same blocks reads them again, as a write may change them in between.
 */
void TestEachReadCommandReadsAnew() {
  const char *name = "read again";
  prvsly_test_attach_hard_disk(kTarget, kDiskBlocks * kBlockBytes);
  prvsly_test_fail_reads(false);
  prvsly_test_reset_calls(kReads);
  Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the disk is selected");
  TenCommand(kReadTen, kCommandStart, kCommandBlocks);
  static_cast<void>(ReceivedAsRead(kCommandStart, kCommandBlocks));
  TenCommand(kReadTen, kCommandStart, kCommandBlocks);
  Check(prvsly_test_call_count(kReads) == 2 && CalledRun(kReads, 1, kCommandStart, kCommandBlocks), name,
        "the second command reads its blocks from the image again");
}

/**
 * @brief A read command that runs over the disk's end reads the blocks before
 *        the end in one read, and ends in CHECK CONDITION at the first block beyond it.
 */
void TestAReadOverTheEnd() {
  const char *name = "read over the end";
  prvsly_test_attach_hard_disk(kTarget, kDiskBlocks * kBlockBytes);
  prvsly_test_fail_reads(false);
  prvsly_test_reset_calls(kReads);
  const auto first = static_cast<uint32_t>(kDiskBlocks) - kBlocksBeforeTheEnd;
  Check(!SCSIdisk_Select(kInitiator, kTarget), name, "the disk is selected");
  TenCommand(kReadTen, first, kOverEndBlocks);
  Check(prvsly_test_call_count(kReads) == 1 && CalledRun(kReads, 0, first, kBlocksBeforeTheEnd), name,
        "the blocks before the end are read in one read");
  Check(ReceivedAsRead(first, kBlocksBeforeTheEnd), name, "and sent as the image holds them");
  Check(SCSIbus.phase == PHASE_ST && SCSIdisk_Send_Status() == kStatusCheckCondition, name,
        "the first block beyond the end ends the command in CHECK CONDITION");
  RequestSenseCommand();
  Check(scsi_buffer.data[kSenseKeyByte] == kSenseIllegalRequest && scsi_buffer.data[kSenseCodeByte] == kSenseInvalidBlock,
        name, "REQUEST SENSE names a block beyond the end");
  Check(scsi_buffer.data[kSenseInfoLastByte] == kDiskBlocks, name, "and that block");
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
  TestACommandIsOneWrite();
  TestALongCommandIsWrittenInRuns();
  TestAFailedRunNamesItsFirstBlock();
  TestAnUnfinishedCommandIsWrittenBeforeTheNext();
  TestEjectWritesTheBlocksSentSoFar();
  TestBlocksBeforeTheEndAreWritten();
  TestTheImageIsUnbuffered();
  TestACommandIsOneRead();
  TestALongReadIsReadInRuns();
  TestEachReadCommandReadsAnew();
  TestAReadOverTheEnd();
  return prvsly::test::Finish();
}
