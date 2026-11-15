//
// scsi_test_stubs.c
//
// The stand-ins scsi_read_error_test links Previous's scsi.c with: the
// configuration, the image file, the statusbar, the activity output and the
// log, which scsi.c calls in Previous's file.c, statusbar and debug/log.c.
// The image lives in memory with one distinct byte per block. The test says
// when reading or writing it fails, counts file transfers and sector activity,
// and reads written bytes back.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "configuration.h"
#include "file.h"
#include "log.h"
#include "scsi.h"
#include "statusbar.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/// Previous's settings, which scsi.c reads for each target.
CNF_PARAMS ConfigureParams;

/// The test disk's capacity in bytes: `64` blocks of `512` bytes.
enum { TEST_DISK_BYTES = 64 * 512 };
/// The image's size in bytes, as `File_Length()` reports it.
static off_t s_image_size = 0;
/// The image's bytes, initialized to one distinct byte per block.
static uint8_t s_image[TEST_DISK_BYTES];
/// Whether `File_Read()` reports a failed read.
static bool s_read_fails = false;
/// Whether `File_Write()` reports a failed write.
static bool s_write_fails = false;
/// The read block that fails when contained in a file operation, or `-1` for none.
static int64_t s_read_failure_block = -1;
/// The write block that fails when contained in a file operation, or `-1` for none.
static int64_t s_write_failure_block = -1;
/// How many SCSI sector reads and writes reported activity.
static unsigned s_scsi_activity_count = 0;
/// How many file reads the disk image received.
static unsigned s_file_read_count = 0;
/// How many file writes the disk image received.
static unsigned s_file_write_count = 0;
/// How many image closes the disk received.
static unsigned s_file_close_count = 0;
/// The address `File_Open()` hands out: never read, only compared with `NULL`.
static char s_image_handle = 0;

void prvsly_scsi_activity(void) {
  s_scsi_activity_count++;
}

void prvsly_test_reset_scsi_activity(void) {
  s_scsi_activity_count = 0;
}

unsigned prvsly_test_scsi_activity_count(void) {
  return s_scsi_activity_count;
}

unsigned prvsly_test_file_read_count(void) {
  return s_file_read_count;
}

unsigned prvsly_test_file_write_count(void) {
  return s_file_write_count;
}

unsigned prvsly_test_file_close_count(void) {
  return s_file_close_count;
}

void prvsly_test_fail_reads(bool fail) {
  s_read_fails = fail;
}

void prvsly_test_fail_writes(bool fail) {
  s_write_fails = fail;
}

void prvsly_test_fail_read_block(int64_t block) {
  s_read_failure_block = block;
}

void prvsly_test_fail_write_block(int64_t block) {
  s_write_failure_block = block;
}

void prvsly_test_shadow_writes(bool enabled) {
  ConfigureParams.SCSI.nWriteProtection = enabled ? WRITEPROT_ON : WRITEPROT_OFF;
}

void prvsly_test_attach_hard_disk(uint8_t target, int64_t size) {
  s_read_fails = false;
  s_write_fails = false;
  s_read_failure_block = -1;
  s_write_failure_block = -1;
  s_image_size = (off_t)size;
  for (uint32_t block = 0; block < TEST_DISK_BYTES / 512; block++) {
    memset(s_image + block * 512, (int)block, 512);
  }
  ConfigureParams.SCSI.target[target].nDeviceType = SD_HARDDISK;
  ConfigureParams.SCSI.target[target].bDiskInserted = true;
  ConfigureParams.SCSI.target[target].bWriteProtected = false;
  ConfigureParams.SCSI.nWriteProtection = WRITEPROT_OFF;
  strncpy(ConfigureParams.SCSI.target[target].szImageName, "p156-test.img",
          sizeof(ConfigureParams.SCSI.target[target].szImageName) - 1);
  SCSI_Insert(target);
}

off_t File_Length(const char *pszFileName) {
  (void)pszFileName;
  return s_image_size;
}

FILE *File_Open(const char *path, const char *mode) {
  (void)path;
  (void)mode;
  return (FILE *)&s_image_handle;
}

FILE *File_Close(FILE *fp) {
  (void)fp;
  s_file_close_count++;
  return NULL;
}

/// Whether a file operation covers the block chosen to fail.
static bool FailsSelectedBlock(int64_t block, off_t offset, uint32_t size) {
  if (block < 0 || offset < 0) {
    return false;
  }
  const uint64_t first = (uint64_t)offset;
  const uint64_t failing = (uint64_t)block * 512;
  return failing >= first && failing - first < size;
}

bool File_Read(uint8_t *data, uint32_t size, off_t offset, FILE *fp) {
  (void)fp;
  s_file_read_count++;
  if (s_read_fails || FailsSelectedBlock(s_read_failure_block, offset, size) || offset < 0 ||
      (uint64_t)offset > (uint64_t)s_image_size || size > (uint64_t)s_image_size - (uint64_t)offset) {
    return false;
  }
  memcpy(data, s_image + (uint64_t)offset, size);
  return true;
}

bool File_Write(uint8_t *data, uint32_t size, off_t offset, FILE *fp) {
  (void)fp;
  s_file_write_count++;
  if (s_write_fails || FailsSelectedBlock(s_write_failure_block, offset, size) || offset < 0 ||
      (uint64_t)offset > (uint64_t)s_image_size || size > (uint64_t)s_image_size - (uint64_t)offset) {
    return false;
  }
  memcpy(s_image + (uint64_t)offset, data, size);
  return true;
}

void Statusbar_BlinkLed(drive_index_t drive) {
  (void)drive;
}

void Statusbar_AddMessage(const char *msg, uint32_t msecs) {
  (void)msg;
  (void)msecs;
}

void Log_PrintfInt(LOGTYPE nType, const char *psFormat, ...) {
  (void)nType;
  (void)psFormat;
}
