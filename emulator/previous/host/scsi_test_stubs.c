//
// scsi_test_stubs.c
//
// The stand-ins scsi_read_error_test links Previous's scsi.c with: the
// configuration, the image file, the statusbar, the activity output and the
// log, which scsi.c calls in Previous's file.c, statusbar and debug/log.c.
// Reads give a pattern, one byte per block (`prvsly_test_pattern_byte()`).
// Writes go to a copy of the image in memory. The first `TEST_CALLS_KEPT`
// reads and writes are kept with their place and size, and `setvbuf()`, which
// the test build of scsi.c calls as `prvsly_test_setvbuf()`, keeps the
// buffering it gives the image's stream. The test says when reading or
// writing fails and counts each reported sector access.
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

/// How many calls of `File_Read()` and of `File_Write()` are kept with their
/// place and size: `256`, one for each block of the longest READ (6) or
/// WRITE (6), so every piece of any command is kept however small scsi.c makes them.
#define TEST_CALLS_KEPT 256
/// What `prvsly_test_pattern_byte()` takes a block's number modulo: `255`, so
/// the byte plus one is never `0`, which the image holds where nothing was written.
#define TEST_PATTERN_CYCLE 255
/// The buffering `prvsly_test_image_buffering()` reports before `setvbuf()`
/// gave the image's stream any: `-1`, none of `_IONBF`, `_IOLBF` and `_IOFBF`.
#define TEST_NO_BUFFERING_SET (-1)

/// The calls of `File_Read()` or of `File_Write()` since the last reset.
struct test_calls {
  /// How many there were, failed ones included; `0` at the start.
  unsigned count;
  /// Where each of the first `TEST_CALLS_KEPT` began, in bytes.
  off_t offsets[TEST_CALLS_KEPT];
  /// How many bytes each of the first `TEST_CALLS_KEPT` asked for.
  uint32_t sizes[TEST_CALLS_KEPT];
};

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
/// The calls of `File_Read()` since the last reset; none at the start.
static struct test_calls s_reads = {0};
/// The calls of `File_Write()` since the last reset; none at the start.
static struct test_calls s_writes = {0};
/// The buffering `setvbuf()` last gave the image's stream: `_IONBF`, `_IOLBF`
/// or `_IOFBF`, and `TEST_NO_BUFFERING_SET` before it gave any.
static int s_image_buffering = TEST_NO_BUFFERING_SET;

/**
 * @brief The kept calls of one of the two functions.
 * @param writes `true` for `File_Write()`'s, `false` for `File_Read()`'s.
 * @return Their record.
 */
static struct test_calls *calls_of(bool writes) {
  return writes ? &s_writes : &s_reads;
}

/**
 * @brief Counts a call and keeps its place and size while fewer than `TEST_CALLS_KEPT` are kept.
 * @param calls The record of the function called.
 * @param offset Where the call began, in bytes.
 * @param size How many bytes it asked for.
 */
static void keep_call(struct test_calls *calls, off_t offset, uint32_t size) {
  if (calls->count < TEST_CALLS_KEPT) {
    calls->offsets[calls->count] = offset;
    calls->sizes[calls->count] = size;
  }
  calls->count++;
}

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

/**
 * @brief Forgets the calls of `File_Read()` or of `File_Write()` so far, so the next one is number `0`.
 * @param writes `true` for `File_Write()`'s, `false` for `File_Read()`'s.
 */
void prvsly_test_reset_calls(bool writes) {
  calls_of(writes)->count = 0;
}

/**
 * @brief The calls of `File_Read()` or of `File_Write()` since the last reset, failed ones included.
 * @param writes `true` for `File_Write()`'s, `false` for `File_Read()`'s.
 * @return Their number.
 */
unsigned prvsly_test_call_count(bool writes) {
  return calls_of(writes)->count;
}

/**
 * @brief Where a call of `File_Read()` or of `File_Write()` began.
 * @param writes `true` for `File_Write()`'s, `false` for `File_Read()`'s.
 * @param index The call's number since the last reset, from `0`.
 * @return Its offset in bytes, or `-1` for a number from `TEST_CALLS_KEPT` on.
 */
int64_t prvsly_test_call_offset(bool writes, unsigned index) {
  return index < TEST_CALLS_KEPT ? (int64_t)calls_of(writes)->offsets[index] : -1;
}

/**
 * @brief How many bytes a call of `File_Read()` or of `File_Write()` asked for.
 * @param writes `true` for `File_Write()`'s, `false` for `File_Read()`'s.
 * @param index The call's number since the last reset, from `0`.
 * @return Its size in bytes, or `0` for a number from `TEST_CALLS_KEPT` on.
 */
uint32_t prvsly_test_call_size(bool writes, unsigned index) {
  return index < TEST_CALLS_KEPT ? calls_of(writes)->sizes[index] : 0;
}

/**
 * @brief The byte every byte of a block holds in the pattern `File_Read()` gives.
 * @param block The block's number, in blocks of `SCSI_BLOCKSIZE`.
 * @return The number modulo `TEST_PATTERN_CYCLE`, plus one, so never `0`.
 */
uint8_t prvsly_test_pattern_byte(int64_t block) {
  return (uint8_t)(block % TEST_PATTERN_CYCLE + 1);
}

/**
 * @brief The buffering `setvbuf()` last gave the image's stream.
 * @return `_IONBF`, `_IOLBF` or `_IOFBF`, or `TEST_NO_BUFFERING_SET` where it
 *         gave none since the disk was attached.
 */
int prvsly_test_image_buffering(void) {
  return s_image_buffering;
}

/**
 * @brief Stands for `setvbuf()` in the test build of scsi.c, whose streams are
 *        no streams, and keeps the buffering given to the image's.
 * @param stream The stream, the image's or another.
 * @param buffer The buffer to use, unused.
 * @param mode `_IONBF`, `_IOLBF` or `_IOFBF`.
 * @param size The buffer's size, unused.
 * @return `0`, as `setvbuf()` does when it succeeds.
 */
int prvsly_test_setvbuf(FILE *stream, char *buffer, int mode, size_t size) {
  (void)buffer;
  (void)size;
  if (stream == (FILE *)&s_image_handle) {
    s_image_buffering = mode;
  }
  return 0;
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
 * @brief Attaches a writable hard disk image of the given size at a target,
 *        with nothing written yet and no buffering given to its stream yet.
 * @param target The SCSI target, from `0` to `ESP_MAX_DEVS` minus one.
 * @param size The image's size in bytes.
 */
void prvsly_test_attach_hard_disk(uint8_t target, int64_t size) {
  s_image_size = (off_t)size;
  free(s_written);
  s_written = calloc((size_t)size, 1);
  s_image_buffering = TEST_NO_BUFFERING_SET;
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
 * @brief Reads the pattern, each byte `prvsly_test_pattern_byte()` of its block, and keeps the call's place and size.
 * @param data Where the bytes go.
 * @param size How many bytes, whole blocks of `SCSI_BLOCKSIZE`.
 * @param offset Where they begin in the image.
 * @param fp The file, unused.
 * @return `false` while `prvsly_test_fail_reads()` says so or for no bytes,
 *         as `fread()` reads no element of size `0`; `true` otherwise.
 */
bool File_Read(uint8_t *data, uint32_t size, off_t offset, FILE *fp) {
  (void)fp;
  keep_call(&s_reads, offset, size);
  if (s_read_fails || size == 0) {
    return false;
  }
  for (uint32_t index = 0; index < size; index++) {
    data[index] = prvsly_test_pattern_byte((offset + index) / SCSI_BLOCKSIZE);
  }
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
  keep_call(&s_writes, offset, size);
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
