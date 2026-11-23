/**
 * @file prefix.h
 * @brief Included before each of Previous's files, on every machine.
 *
 * Some of Previous's files count on `<inttypes.h>`, `<stdbool.h>` or
 * `<stdio.h>` having been included before them, which Previous's own build
 * happens to do; they come first here, so every file builds on its own.
 *
 * Previous saves its settings through a temporary file (`cfgopts.c`), and
 * `tmpfile()` is made one in memory (`temporary_file.cpp`). newlib's makes
 * its file in `/tmp` (`P_tmpdir` in its `<stdio.h>`), which the card has no
 * folder for, and removes it while it is open (its `stdio/tmpfile.c`),
 * which FatFs doesn't allow. The desktop simulator saves the same way as
 * the Pi.
 *
 * It also declares the calls Previous's `File_Read` and `File_Write` make
 * around each read and write of a disk image, which the front end times and
 * counts (`host_file_read_begin()`), the ones `scsi_write_sector` makes around
 * its test-build profiler step, the one `SCSIdisk_Time` makes with each wait
 * it models for the NeXT's disk (`host_scsi_time_modeled()`), the one to the
 * front end after each write to a file of the NeXT's (`host_file_written()`), the one its `memory_init` and
 * `memory_uninit` make with the size of the NeXT's RAM
 * (`host_ram_allocated()`), and the call that reads the NeXT's Ethernet chip
 * for the admin (`prvsly_ethernet_read()`).
 *
 * Every build of Previous's files includes this with `-include`
 * (`PRVSLY_PREVIOUS_PREFIX` in `emulator/previous/host/module.mk`, used by
 * `scripts/build/previous_library.mk`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_HOST_PREFIX_H_
#define PRVSLY_EMULATOR_PREVIOUS_HOST_PREFIX_H_

#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "emulator/previous/host/ethernet_reading.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief A temporary file in memory, which is gone once it is closed.
 *
 * Previous's `File_OpenTempFile` (`file.c`) opens it through `tmpfile()`,
 * and its settings are written to it before they replace `previous.cfg`
 * (`cfgopts.c`).
 *
 * @return The file, empty and open for reading and writing, holding at most
 *         256 KiB (`kTemporaryFileBytes` in `temporary_file.cpp`); `NULL`
 *         if there is no memory for it.
 */
FILE *prvsly_temporary_file(void);

#ifndef PRVSLY_TEST_API
#if __has_include("prvsly_test_api.h")
#include "prvsly_test_api.h"
#endif
#endif

/**
 * @brief A read of one of the NeXT's disk images begins.
 *
 * Previous's `File_Read()` (`file.c`) calls it before each read, which the
 * SCSI disks, the floppy disks and the magneto-optical disks read their
 * images through, and `host_file_read_end()` after it, whether the read
 * succeeded or failed (`patches/previous/file_read_profile.diff`). The front
 * end adds the time between the two to the speed report's `disk` share
 * (`PRVSLY_PROFILE_DISK` in `emulator/previous/profile/profile.h`), counts the
 * read with its bytes and time in the speed reading's disk totals
 * (`DiskTally` in `emulator/previous/machine/disk_tally.hpp`), and a test
 * build's profiler records it as a `File read` step. The emulator's thread
 * calls it, and reads never overlap.
 *
 * @param size The bytes `File_Read()` is asked to read, any.
 */
void host_file_read_begin(uint32_t size);
/** @brief The read that `host_file_read_begin()` began has ended, whether it
 *         succeeded or failed; the emulator's thread calls it. */
void host_file_read_end(void);
/**
 * @brief A write of one of the NeXT's disk images begins.
 *
 * Previous's `File_Write()` (`file.c`) calls it before each write and flush,
 * which the disks write their images through, as do a printout and a
 * recording of the NeXT's sound their files (`grab.c`), and
 * `host_file_write_end()` after them, whether they succeeded or failed
 * (`patches/previous/file_written_hook.diff`). The front end adds the time
 * between the two to the speed report's `disk` share, counts the write in the
 * disk totals, and a test build's profiler records it as a `File write` step,
 * as for a read (`host_file_read_begin()`). The emulator's thread calls it,
 * and writes never overlap each other or a read.
 *
 * @param size The bytes `File_Write()` is asked to write, any.
 */
void host_file_write_begin(uint32_t size);
/** @brief The write that `host_file_write_begin()` began has ended, whether
 *         it succeeded or failed; the emulator's thread calls it. */
void host_file_write_end(void);

#if defined(PRVSLY_TEST_API) && PRVSLY_TEST_API
/** @brief Begins the profiler's step around one SCSI block write, on the emulator's thread. */
void host_scsi_write_begin(void);
/** @brief Ends the profiler's step around one SCSI block write, on the emulator's thread. */
void host_scsi_write_end(void);
#else
/** @brief Leaves a SCSI block write without a profiler step in a build that has none. */
static inline void host_scsi_write_begin(void) {}
/** @brief Leaves a SCSI block write without a profiler step in a build that has none. */
static inline void host_scsi_write_end(void) {}
#endif

/**
 * @brief Notes the wait Previous's SCSI model gives the NeXT for one transfer
 *        of its disk.
 *
 * Previous's `SCSIdisk_Time()` (`scsi.c`) calls it with each wait it hands
 * out, as the patch `patches/previous/scsi_time_modeled.diff` has it. Its
 * only caller, `esp_transfer_info()` (`esp.c`), gives that wait to
 * `CycInt_AddTimeEvent()`: in cycle time the NeXT waits as long, in variable
 * time (`bRealtime`) Previous waits `100` µs instead. The front end adds it to
 * the speed reading's disk totals (`DiskTally` in
 * `emulator/previous/machine/disk_tally.hpp`). The emulator's thread calls it.
 *
 * @param microseconds The wait, in microseconds of the NeXT's time: the seek
 *        and the sectors Previous's model gives the transfer, at least `100`.
 */
void host_scsi_time_modeled(int64_t microseconds);

/**
 * @brief Notes that Previous wrote to one of the NeXT's files.
 *
 * Previous's `File_Write` (`file.c`) calls it after each write and flush that
 * succeeded, so the front end pushes the NeXT's files out to the card once
 * the NeXT has stopped writing (`patches/previous/file_written_hook.diff`,
 * `core/next/file_sync.hpp`). The emulator's thread calls it.
 *
 * @param size The bytes written, any.
 */
void host_file_written(uint32_t size);

/**
 * @brief Notes how much RAM Previous holds for the NeXT.
 *
 * Previous's `memory_init` (`cpu/memory.c`) calls it once it has allocated the
 * NeXT's RAM, and its `memory_uninit` once it has freed it again, as the patch
 * `patches/previous/ram_allocated_hook.diff` has it. The emulator tells the
 * figure to the admin (`prvsly_next_ram_megabytes()`). The emulator's thread
 * calls it.
 *
 * @param bytes The bytes of the NeXT's RAM Previous allocated: `33554432`,
 *        `67108864` or `134217728` by the machine (32, 64 or 128 MB), its
 *        video memory and ROM left out; `0` once it is freed or its allocation
 *        failed.
 */
void host_ram_allocated(uint32_t bytes);

/**
 * @brief A turn of Previous's sync between two polls of its events.
 *
 * Previous's `Main_EventHandler()` (`main.c`) syncs the NeXT's time with the
 * real time 1000 times a second of the NeXT's time and polls its events on
 * every fifth turn, 200 times a second, as the patch
 * `patches/previous/main_sync_turns.diff` has it. It calls this on the four
 * turns between, before it syncs, and the front end shows a frame there
 * where one is due (`ShowDueFrame()` in
 * `emulator/previous/machine/front_end.cpp`). The emulator's thread calls it.
 */
void host_frame_turn(void);

#ifdef __cplusplus
}
#endif

/** Previous's temporary files are in memory: every `tmpfile()` in a file
 *  of Previous's is `prvsly_temporary_file()`. */
#define tmpfile() prvsly_temporary_file()

#endif /* PRVSLY_EMULATOR_PREVIOUS_HOST_PREFIX_H_ */
