/**
 * @file fat16_volume.hpp
 * @brief An empty FAT16 volume in memory, which Circle's real FatFs (addon/fatfs/ff.c) reads and writes in the host
 *        tests that build it with the board's options.
 *
 * `fat16_volume.cpp` defines FatFs's disk layer (`disk_read()`, `disk_write()` and the rest), its heap
 * (`ff_memalloc()`, `ff_memfree()`), its volume lock and its clock for that volume, so a test links it with FatFs's
 * objects and mounts the volume as `"SD:"`. Every test program has its own volume.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_TESTS_CIRCLE_STUBS_FAT16_VOLUME_HPP_
#define PRVSLY_TESTS_CIRCLE_STUBS_FAT16_VOLUME_HPP_

namespace prvsly::test {

/// FatFs's sector size here (`FF_MAX_SS`): `512` bytes. A cluster is one sector.
inline constexpr unsigned kFat16SectorBytes = 512;

/**
 * @brief Makes the volume empty: a boot sector, one FAT, a root folder of `512` entries and `8192` clusters of one
 *        sector each, about 4 MiB of room.
 */
void FormatFat16Volume();

/**
 * @brief How many times FatFs read from the volume.
 * @return The `disk_read()` calls since the program started, `0` at its start.
 */
unsigned Fat16SectorReads();

/**
 * @brief How many times FatFs wrote to the volume.
 * @return The `disk_write()` calls since the program started or since `ForgetFat16Writes()`, `0` at the start.
 */
unsigned Fat16Writes();

/**
 * @brief The most sectors one write of FatFs held.
 * @return The largest `count` of a `disk_write()` call since the program started or since `ForgetFat16Writes()`,
 *         `0` at the start.
 */
unsigned Fat16LargestWrite();

/**
 * @brief Starts `Fat16Writes()` and `Fat16LargestWrite()` again from `0`.
 */
void ForgetFat16Writes();

/**
 * @brief How many blocks FatFs holds on the heap.
 * @return The blocks `ff_memalloc()` gave and `ff_memfree()` did not take back yet, `0` at the start.
 */
int Fat16HeldBlocks();

}  // namespace prvsly::test

#endif  // PRVSLY_TESTS_CIRCLE_STUBS_FAT16_VOLUME_HPP_
