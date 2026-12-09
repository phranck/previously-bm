/**
 * @file fat16_volume.cpp
 * @brief The FAT16 volume in memory of `fat16_volume.hpp`, and FatFs's disk layer, heap, lock and clock for it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "tests/circle/stubs/fat16_volume.hpp"

#include <ff.h>

#include <diskio.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <vector>

namespace {

using prvsly::test::kFat16SectorBytes;

constexpr unsigned kEntryBytes = 32;      ///< A directory entry's bytes.
constexpr unsigned kReservedSectors = 1;  ///< The boot sector.
constexpr unsigned kFatSectors = 33;      ///< One FAT16, room for the clusters' entries.
constexpr unsigned kRootEntries = 512;    ///< The root folder's entries.
constexpr unsigned kRootSectors = kRootEntries * kEntryBytes / kFat16SectorBytes;  ///< Its sectors.
constexpr unsigned kClusters = 8192;      ///< Enough for FAT16 (4085 or more), a sector each.
/// The volume's sectors.
constexpr unsigned kVolumeSectors = kReservedSectors + kFatSectors + kRootSectors + kClusters;

/// Where the boot sector holds each field `FormatFat16Volume()` writes, by the field's name in FatFs's `ff.c`.
namespace boot {
constexpr std::size_t kBytesPerSector = 11;     ///< `BPB_BytsPerSec`, 16 bits.
constexpr std::size_t kSectorsPerCluster = 13;  ///< `BPB_SecPerClus`, 8 bits.
constexpr std::size_t kReservedCount = 14;      ///< `BPB_RsvdSecCnt`, 16 bits.
constexpr std::size_t kFatCount = 16;           ///< `BPB_NumFATs`, 8 bits.
constexpr std::size_t kRootEntryCount = 17;     ///< `BPB_RootEntCnt`, 16 bits.
constexpr std::size_t kTotalSectors = 19;       ///< `BPB_TotSec16`, 16 bits.
constexpr std::size_t kMedia = 21;              ///< `BPB_Media`, 8 bits.
constexpr std::size_t kFatSize = 22;            ///< `BPB_FATSz16`, 16 bits.
constexpr std::size_t kBootSignature = 38;      ///< `BS_BootSig`, 8 bits.
constexpr std::size_t kFileSystemType = 54;     ///< `BS_FilSysType`, 8 characters.
constexpr std::size_t kSignature = 510;         ///< `BS_55AA`, 16 bits.
}  // namespace boot

/// The jump instruction a FAT boot sector starts with: a short jump (`0xEB`), which `check_fs()` in `ff.c` looks for.
constexpr std::array<BYTE, 3> kJump = {0xEB, 0x3C, 0x90};
constexpr BYTE kSectorsInCluster = 1;            ///< A cluster is one sector.
constexpr BYTE kFats = 1;                        ///< One FAT, no copy.
constexpr BYTE kFixedMedia = 0xF8;               ///< `BPB_Media` of a fixed disk.
constexpr BYTE kExtendedBootSignature = 0x29;    ///< `BS_BootSig`: the fields after it are there.
constexpr std::string_view kFat16Type = "FAT16   ";  ///< `BS_FilSysType`, padded with spaces to 8 characters.
constexpr unsigned kBootSectorSignature = 0xAA55;  ///< `BS_55AA`, the boot sector's signature.
constexpr unsigned kFatEntryMedia = 0xFFF8;      ///< FAT entry 0: the media byte, its other bits set.
constexpr unsigned kFatEntryEnd = 0xFFFF;        ///< FAT entry 1: an end of chain, the volume clean.
constexpr std::size_t kFatEntryBytes = 2;        ///< A FAT16 entry's bytes.

/// The volume and what the tests count of FatFs's use of it.
struct Fat16State {
  /// The volume's sectors, all `0` until `FormatFat16Volume()`; `disk_read()` and `disk_write()` reach them.
  std::vector<BYTE> volume = std::vector<BYTE>(std::size_t{kVolumeSectors} * kFat16SectorBytes);
  unsigned sectorReads = 0;  ///< The `disk_read()` calls so far, `0` at the start.
  unsigned writes = 0;       ///< The `disk_write()` calls since the start or `ForgetFat16Writes()`, `0` at the start.
  unsigned largestWrite = 0; ///< The largest `count` of those calls, `0` at the start.
  int blocks = 0;            ///< The blocks `ff_memalloc()` gave and `ff_memfree()` didn't take back, `0` at the start.
};

/**
 * @brief The program's one volume, made at its first use. A test runs on one thread, so nothing guards it.
 * @return The volume and its counts.
 */
Fat16State &State() {
  static Fat16State state;
  return state;
}

/**
 * @brief Writes a 16-bit little endian number into the volume.
 * @param at Its first byte.
 * @param value The number.
 */
void Put16(std::size_t at, unsigned value) {
  constexpr unsigned kByteBits = 8;
  State().volume.at(at) = static_cast<BYTE>(value);
  State().volume.at(at + 1) = static_cast<BYTE>(value >> kByteBits);
}

}  // namespace

namespace prvsly::test {

void FormatFat16Volume() {
  std::vector<BYTE> &volume = State().volume;
  std::ranges::fill(volume, 0);
  std::ranges::copy(kJump, volume.begin());
  Put16(boot::kBytesPerSector, kFat16SectorBytes);
  volume.at(boot::kSectorsPerCluster) = kSectorsInCluster;
  Put16(boot::kReservedCount, kReservedSectors);
  volume.at(boot::kFatCount) = kFats;
  Put16(boot::kRootEntryCount, kRootEntries);
  Put16(boot::kTotalSectors, kVolumeSectors);
  volume.at(boot::kMedia) = kFixedMedia;
  Put16(boot::kFatSize, kFatSectors);
  volume.at(boot::kBootSignature) = kExtendedBootSignature;
  for (std::size_t index = 0; index < kFat16Type.size(); ++index) {
    volume.at(boot::kFileSystemType + index) = static_cast<BYTE>(kFat16Type.at(index));
  }
  Put16(boot::kSignature, kBootSectorSignature);
  const std::size_t fat = std::size_t{kReservedSectors} * kFat16SectorBytes;
  Put16(fat, kFatEntryMedia);
  Put16(fat + kFatEntryBytes, kFatEntryEnd);
}

unsigned Fat16SectorReads() { return State().sectorReads; }

unsigned Fat16Writes() { return State().writes; }

unsigned Fat16LargestWrite() { return State().largestWrite; }

void ForgetFat16Writes() {
  State().writes = 0;
  State().largestWrite = 0;
}

int Fat16HeldBlocks() { return State().blocks; }

}  // namespace prvsly::test

extern "C" {

/** @brief The volume is always there. @return `0`, ready. */
DSTATUS disk_initialize(BYTE /*pdrv*/) { return 0; }

/** @brief The volume is always ready. @return `0`, ready. */
DSTATUS disk_status(BYTE /*pdrv*/) { return 0; }

/**
 * @brief Reads sectors of the volume, and counts the call.
 * @param buff Where they go.
 * @param sector The first.
 * @param count How many.
 * @return `RES_OK`, or `RES_PARERR` past the volume's end.
 */
DRESULT disk_read(BYTE /*pdrv*/, BYTE *buff, LBA_t sector, UINT count) {
  if (sector + count > kVolumeSectors) {
    return RES_PARERR;
  }
  ++State().sectorReads;
  std::memcpy(buff, &State().volume.at(std::size_t{sector} * kFat16SectorBytes),
              std::size_t{count} * kFat16SectorBytes);
  return RES_OK;
}

/**
 * @brief Writes sectors of the volume, and counts the call and its sectors.
 * @param buff What to write.
 * @param sector The first.
 * @param count How many.
 * @return `RES_OK`, or `RES_PARERR` past the volume's end.
 */
DRESULT disk_write(BYTE /*pdrv*/, const BYTE *buff, LBA_t sector, UINT count) {
  if (sector + count > kVolumeSectors) {
    return RES_PARERR;
  }
  ++State().writes;
  State().largestWrite = std::max(State().largestWrite, static_cast<unsigned>(count));
  std::memcpy(&State().volume.at(std::size_t{sector} * kFat16SectorBytes), buff,
              std::size_t{count} * kFat16SectorBytes);
  return RES_OK;
}

/** @brief The volume needs no control command. @return `RES_OK`. */
DRESULT disk_ioctl(BYTE /*pdrv*/, BYTE /*cmd*/, void * /*buff*/) { return RES_OK; }

/**
 * @brief Gives FatFs a block, and counts it.
 * @param msize Its bytes.
 * @return The block.
 */
void *ff_memalloc(UINT msize) {
  ++State().blocks;
  return std::malloc(msize);  // NOLINT(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory): FatFs's C interface returns a plain pointer, which it gives back with ff_memfree()
}

/**
 * @brief Takes a block back from FatFs.
 * @param mblock The block, or `nullptr`, which is not counted.
 */
void ff_memfree(void *mblock) {
  if (mblock != nullptr) {
    --State().blocks;
  }
  std::free(mblock);  // NOLINT(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory): see ff_memalloc()
}

/** @brief A test runs on one thread, so the volume lock is nothing. @return `1`, made. */
int ff_mutex_create(int /*vol*/) { return 1; }

/** @brief There is no lock to delete. */
void ff_mutex_delete(int /*vol*/) {}

/** @brief The lock is always free. @return `1`, taken. */
int ff_mutex_take(int /*vol*/) { return 1; }

/** @brief There is no lock to give back. */
void ff_mutex_give(int /*vol*/) {}

/** @brief The files need no real time. @return `0`. */
DWORD get_fattime() { return 0; }

}  // extern "C"
