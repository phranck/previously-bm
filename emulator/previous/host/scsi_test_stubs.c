//
// scsi_test_stubs.c
//
// The stand-ins scsi_read_error_test links Previous's scsi.c with: the
// configuration, the image file, the statusbar, the activity output and the
// log, which scsi.c calls in Previous's file.c, statusbar and debug/log.c.
// The image is a pattern in memory, one byte per block, and the test says
// when reading or writing it fails and counts each reported sector access.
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

/// The image's size in bytes, as `File_Length()` reports it.
static off_t s_image_size = 0;
/// Whether `File_Read()` reports a failed read.
static bool s_read_fails = false;
/// Whether `File_Write()` reports a failed write.
static bool s_write_fails = false;
/// How many SCSI sector reads and writes reported activity.
static unsigned s_scsi_activity_count = 0;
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

void prvsly_test_fail_reads(bool fail) {
  s_read_fails = fail;
}

void prvsly_test_fail_writes(bool fail) {
  s_write_fails = fail;
}

void prvsly_test_attach_hard_disk(uint8_t target, int64_t size) {
  s_image_size = (off_t)size;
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
  return NULL;
}

bool File_Read(uint8_t *data, uint32_t size, off_t offset, FILE *fp) {
  (void)fp;
  if (s_read_fails) {
    return false;
  }
  memset(data, (int)((offset / size) & 0xFF), size);
  return true;
}

bool File_Write(uint8_t *data, uint32_t size, off_t offset, FILE *fp) {
  (void)data;
  (void)size;
  (void)offset;
  (void)fp;
  return !s_write_fails;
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
