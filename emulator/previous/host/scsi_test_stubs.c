//
// scsi_test_stubs.c
//
// The stand-ins scsi_read_error_test links Previous's scsi.c with: the
// configuration, the image file, the statusbar, the activity output and the
// log, which scsi.c calls in Previous's file.c, statusbar and debug/log.c.
// Reads give a pattern, one byte per block. Writes go to a copy of the image
// in memory, and the first `TEST_WRITES_KEPT` of them are kept with their
// place and size. The test says when reading or writing fails and counts
// each reported sector access.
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
#include <stdlib.h>
#include <string.h>

/// How many of `File_Write()`'s calls are kept with their place and size:
/// `256`, one for each block of the longest WRITE (6), so every piece of any
/// write command is kept however small scsi.c makes them.
#define TEST_WRITES_KEPT 256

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
/// The image's bytes as the successful writes left them, `s_image_size` of
/// them; zero where nothing was written, and `NULL` before a disk is attached.
static uint8_t *s_written = NULL;
/// How many times `File_Write()` was called since the last reset, failed calls included.
static unsigned s_write_count = 0;
/// Where each of the first `TEST_WRITES_KEPT` calls of `File_Write()` began, in bytes.
static off_t s_write_offsets[TEST_WRITES_KEPT] = {0};
/// How many bytes each of the first `TEST_WRITES_KEPT` calls of `File_Write()` wrote.
static uint32_t s_write_sizes[TEST_WRITES_KEPT] = {0};

/** @brief Counts one sector access scsi.c reports, as the LED output would show it. */
void prvsly_scsi_activity(void) {
  s_scsi_activity_count++;
}

/** @brief Sets the count of reported sector accesses back to `0`. */
void prvsly_test_reset_scsi_activity(void) {
  s_scsi_activity_count = 0;
}

/**
 * @brief The sector accesses reported since the last reset.
 * @return Their number.
 */
unsigned prvsly_test_scsi_activity_count(void) {
  return s_scsi_activity_count;
}

/**
 * @brief Says whether `File_Read()` fails from now on.
 * @param fail `true` for a failed read, `false` for the pattern.
 */
void prvsly_test_fail_reads(bool fail) {
  s_read_fails = fail;
}

/**
 * @brief Says whether `File_Write()` fails from now on.
 * @param fail `true` for a failed write, `false` for one that reaches the copy of the image.
 */
void prvsly_test_fail_writes(bool fail) {
  s_write_fails = fail;
}

/** @brief Forgets the calls of `File_Write()` so far, so the next one is number `0`. */
void prvsly_test_reset_writes(void) {
  s_write_count = 0;
}

/**
 * @brief The calls of `File_Write()` since the last reset, failed ones included.
 * @return Their number.
 */
unsigned prvsly_test_write_count(void) {
  return s_write_count;
}

/**
 * @brief Where a call of `File_Write()` began.
 * @param index The call's number since the last reset, from `0`.
 * @return Its offset in bytes, or `-1` for a number from `TEST_WRITES_KEPT` on.
 */
int64_t prvsly_test_write_offset(unsigned index) {
  return index < TEST_WRITES_KEPT ? (int64_t)s_write_offsets[index] : -1;
}

/**
 * @brief How many bytes a call of `File_Write()` wrote.
 * @param index The call's number since the last reset, from `0`.
 * @return Its size in bytes, or `0` for a number from `TEST_WRITES_KEPT` on.
 */
uint32_t prvsly_test_write_size(unsigned index) {
  return index < TEST_WRITES_KEPT ? s_write_sizes[index] : 0;
}

/**
 * @brief A byte of the image as the successful writes left it.
 * @param offset The byte's offset in the image.
 * @return The byte, or `0` where nothing was written there or the offset lies outside the image.
 */
uint8_t prvsly_test_written_byte(int64_t offset) {
  return s_written != NULL && offset >= 0 && offset < (int64_t)s_image_size ? s_written[offset] : 0;
}

/**
 * @brief Attaches a writable hard disk image of the given size at a target, with nothing written yet.
 * @param target The SCSI target, from `0` to `ESP_MAX_DEVS` minus one.
 * @param size The image's size in bytes.
 */
void prvsly_test_attach_hard_disk(uint8_t target, int64_t size) {
  s_image_size = (off_t)size;
  free(s_written);
  s_written = calloc((size_t)size, 1);
  ConfigureParams.SCSI.target[target].nDeviceType = SD_HARDDISK;
  ConfigureParams.SCSI.target[target].bDiskInserted = true;
  ConfigureParams.SCSI.target[target].bWriteProtected = false;
  ConfigureParams.SCSI.nWriteProtection = WRITEPROT_OFF;
  strncpy(ConfigureParams.SCSI.target[target].szImageName, "p156-test.img",
          sizeof(ConfigureParams.SCSI.target[target].szImageName) - 1);
  SCSI_Insert(target);
}

/**
 * @brief The image's size, whatever file is named.
 * @param pszFileName The file's name, unused.
 * @return `s_image_size`.
 */
off_t File_Length(const char *pszFileName) {
  (void)pszFileName;
  return s_image_size;
}

/**
 * @brief Opens the image, whatever file and mode are named.
 * @param path The file's name, unused.
 * @param mode The mode, unused.
 * @return `s_image_handle`'s address, which only stands for an open file.
 */
FILE *File_Open(const char *path, const char *mode) {
  (void)path;
  (void)mode;
  return (FILE *)&s_image_handle;
}

/**
 * @brief Closes the image.
 * @param fp The file, unused.
 * @return `NULL`, as Previous's own does.
 */
FILE *File_Close(FILE *fp) {
  (void)fp;
  return NULL;
}

/**
 * @brief Reads the pattern: each byte of a block is the block's number, modulo 256.
 * @param data Where the bytes go.
 * @param size How many bytes, one block.
 * @param offset Where they begin in the image.
 * @param fp The file, unused.
 * @return `false` while `prvsly_test_fail_reads()` says so, `true` otherwise.
 */
bool File_Read(uint8_t *data, uint32_t size, off_t offset, FILE *fp) {
  (void)fp;
  if (s_read_fails) {
    return false;
  }
  memset(data, (int)((offset / size) & 0xFF), size);
  return true;
}

/**
 * @brief Writes into the copy of the image, and keeps the call's place and size.
 * @param data The bytes.
 * @param size How many there are.
 * @param offset Where they begin in the image.
 * @param fp The file, unused.
 * @return `false` while `prvsly_test_fail_writes()` says so or the bytes reach
 *         beyond the image, which then stays as it was; `true` otherwise.
 */
bool File_Write(uint8_t *data, uint32_t size, off_t offset, FILE *fp) {
  (void)fp;
  if (s_write_count < TEST_WRITES_KEPT) {
    s_write_offsets[s_write_count] = offset;
    s_write_sizes[s_write_count] = size;
  }
  s_write_count++;
  if (s_write_fails || s_written == NULL || offset < 0 || offset + (off_t)size > s_image_size) {
    return false;
  }
  memcpy(s_written + offset, data, size);
  return true;
}

/**
 * @brief Does nothing, as the test has no status bar.
 * @param drive The drive whose LED would blink, unused.
 */
void Statusbar_BlinkLed(drive_index_t drive) {
  (void)drive;
}

/**
 * @brief Does nothing, as the test has no status bar.
 * @param msg The message, unused.
 * @param msecs How long it would show, unused.
 */
void Statusbar_AddMessage(const char *msg, uint32_t msecs) {
  (void)msg;
  (void)msecs;
}

/**
 * @brief Drops the log line, as the test reads no log.
 * @param nType The line's level, unused.
 * @param psFormat Its format, unused.
 */
void Log_PrintfInt(LOGTYPE nType, const char *psFormat, ...) {
  (void)nType;
  (void)psFormat;
}
