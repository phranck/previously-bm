//
// fatfs_cluster_map_test.cpp
//
// Tests of the cluster map FatFs makes for a big file as it is opened
// (patches/circle/fatfs_cluster_map.diff), on a FAT16 volume in memory: a
// file of 1 MiB or more gets its map, as big as it needs, and a smaller one
// or one opened to append gets none; a seek back by one cluster costs one
// read with the map and the whole cluster chain without; what is read after
// a seek is the file's; a write inside the file keeps the map and lands
// where it should, and one past the end, like a seek past it, frees the map
// and makes the file grow; and closing a file frees its map.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <ff.h>

#include <diskio.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <vector>

#include "core/testing/check.hpp"

namespace {

using prvsly::test::Check;

constexpr const char *kName = "FatFs cluster map";

constexpr unsigned kSectorBytes = 512;          ///< FatFs's sector size here (FF_MAX_SS).
constexpr unsigned kEntryBytes = 32;            ///< A directory entry's bytes.
constexpr unsigned kReservedSectors = 1;        ///< The boot sector.
constexpr unsigned kFatSectors = 33;            ///< One FAT16, room for the clusters' entries.
constexpr unsigned kRootEntries = 512;          ///< The root directory's entries.
constexpr unsigned kRootSectors = kRootEntries * kEntryBytes / kSectorBytes;  ///< Its sectors.
constexpr unsigned kClusters = 8192;            ///< Enough for FAT16 (4085 or more), a sector each.
/// The volume's sectors.
constexpr unsigned kVolumeSectors = kReservedSectors + kFatSectors + kRootSectors + kClusters;
constexpr unsigned kMapped = 3 * 512 * 1024;    ///< A file the map is made for, 1.5 MiB.
constexpr unsigned kSmall = 512 * 1024;         ///< A file too small for one.
constexpr DWORD kMapFirstItems = 64;            ///< The items a map gets first (CLMT_FIRST_ITEMS).
constexpr unsigned kWholeChainReads = 10;       ///< Fewer FAT sector reads than the big file's chain takes.

/// @brief The volume's sectors; disk_read() and disk_write() reach them.
std::vector<BYTE> s_Volume(std::size_t{kVolumeSectors} * kSectorBytes);
unsigned s_SectorReads = 0;  ///< The disk_read() calls so far.
int s_Blocks = 0;            ///< The blocks ff_memalloc() gave and ff_memfree() didn't take back.

/// @brief Writes a 16-bit little endian number into the volume.
/// @param at Its first byte.
/// @param value The number.
void Put16(std::size_t at, unsigned value) {
  s_Volume.at(at) = static_cast<BYTE>(value);
  s_Volume.at(at + 1) = static_cast<BYTE>(value >> 8U);
}

/// @brief Makes an empty FAT16 volume: a boot sector, one FAT, the root
///        directory and a cluster of one sector for each.
void Format() {
  std::ranges::fill(s_Volume, 0);
  constexpr std::array<BYTE, 3> kJump = {0xEB, 0x3C, 0x90};
  std::ranges::copy(kJump, s_Volume.begin());
  Put16(11, kSectorBytes);        // BPB_BytsPerSec
  s_Volume.at(13) = 1;            // BPB_SecPerClus
  Put16(14, kReservedSectors);    // BPB_RsvdSecCnt
  s_Volume.at(16) = 1;            // BPB_NumFATs
  Put16(17, kRootEntries);        // BPB_RootEntCnt
  Put16(19, kVolumeSectors);      // BPB_TotSec16
  s_Volume.at(21) = 0xF8;         // BPB_Media
  Put16(22, kFatSectors);         // BPB_FATSz16
  s_Volume.at(38) = 0x29;         // BS_BootSig
  constexpr std::string_view kType = "FAT16   ";
  for (std::size_t index = 0; index < kType.size(); ++index) {
    s_Volume.at(54 + index) = static_cast<BYTE>(kType.at(index));  // BS_FilSysType
  }
  Put16(510, 0xAA55);             // BS_55AA
  const std::size_t fat = std::size_t{kReservedSectors} * kSectorBytes;
  Put16(fat, 0xFFF8);             // FAT entry 0: the media byte
  Put16(fat + 2, 0xFFFF);         // FAT entry 1
}

/// @brief The byte a test file holds at an offset.
/// @param offset The offset.
/// @return The byte, which differs from sector to sector.
BYTE Pattern(std::size_t offset) {
  return static_cast<BYTE>((offset * 7) + (offset / kSectorBytes));
}

/// @brief A sector of the pattern.
/// @param offset Its offset in the file.
/// @param inverted Each byte inverted.
/// @return Its bytes.
std::array<BYTE, kSectorBytes> PatternSector(std::size_t offset, bool inverted) {
  std::array<BYTE, kSectorBytes> sector{};
  for (std::size_t index = 0; index < kSectorBytes; ++index) {
    const BYTE byte = Pattern(offset + index);
    sector.at(index) = inverted ? static_cast<BYTE>(~byte) : byte;
  }
  return sector;
}

/// @brief Writes a file and a second one a cluster at a time each, in turn,
///        so the first one's clusters are every other one on the volume.
/// @param path The first file.
/// @param bytes Its bytes.
/// @param other The second.
/// @return Whether both were written.
bool WriteInterleaved(const char *path, unsigned bytes, const char *other) {
  FIL file{};
  FIL filler{};
  if (f_open(&file, path, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK ||
      f_open(&filler, other, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK) {
    return false;
  }
  bool written = true;
  for (unsigned offset = 0; offset < bytes; offset += kSectorBytes) {
    const std::array<BYTE, kSectorBytes> sector = PatternSector(offset, false);
    UINT done = 0;
    UINT filled = 0;
    written = written && f_write(&file, sector.data(), kSectorBytes, &done) == FR_OK && done == kSectorBytes &&
              f_write(&filler, sector.data(), kSectorBytes, &filled) == FR_OK && filled == kSectorBytes;
  }
  return f_close(&file) == FR_OK && f_close(&filler) == FR_OK && written;
}

/// @brief Writes a file in one go.
/// @param path The file.
/// @param bytes Its bytes.
/// @return Whether it was written.
bool WriteWhole(const char *path, unsigned bytes) {
  FIL file{};
  std::vector<BYTE> data(bytes);
  for (std::size_t offset = 0; offset < bytes; ++offset) {
    data.at(offset) = Pattern(offset);
  }
  UINT done = 0;
  return f_open(&file, path, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK &&
         f_write(&file, data.data(), bytes, &done) == FR_OK && done == bytes && f_close(&file) == FR_OK;
}

/// @brief Whether a sector of a file, read after a seek, holds the bytes
///        expected.
/// @param file The file, open.
/// @param offset The sector's offset.
/// @param inverted Whether its pattern is inverted.
/// @return True if it does.
bool Reads(FIL &file, unsigned offset, bool inverted) {
  std::array<BYTE, kSectorBytes> sector{};
  UINT done = 0;
  return f_lseek(&file, offset) == FR_OK && f_read(&file, sector.data(), kSectorBytes, &done) == FR_OK &&
         done == kSectorBytes && sector == PatternSector(offset, inverted);
}

/// @brief The disk reads a seek back by one cluster and a read there cost,
///        at the big file's end.
/// @param file The big file, open.
/// @return The reads.
unsigned SeekBackCost(FIL &file) {
  (void)Reads(file, kMapped - kSectorBytes, false);
  const unsigned before = s_SectorReads;
  (void)Reads(file, kMapped - (2 * kSectorBytes), false);
  return s_SectorReads - before;
}

void TestMaps() {
  FIL file{};
  Check(f_open(&file, "SD:/big.img", FA_READ) == FR_OK && file.cltbl != nullptr, kName,
        "a file of 1 MiB or more gets its map as it is opened");
  Check(file.cltbl != nullptr && file.cltbl[0] > kMapFirstItems, kName,
        "a file in thousands of pieces gets a map as big as it needs");
  Check(Reads(file, kSectorBytes * 1000, false) && Reads(file, 0, false) && Reads(file, kMapped - kSectorBytes, false),
        kName, "what is read after a seek is the file's");
  const unsigned mapped = SeekBackCost(file);
  Check(f_close(&file) == FR_OK && file.cltbl == nullptr && s_Blocks == 0, kName, "closing the file frees its map");

  FIL appended{};
  Check(f_open(&appended, "SD:/big.img", FA_READ | FA_WRITE | FA_OPEN_APPEND) == FR_OK && appended.cltbl == nullptr,
        kName, "a file opened to append gets no map");
  const unsigned unmapped = SeekBackCost(appended);
  Check(mapped == 1 && unmapped > kWholeChainReads, kName,
        "a seek back costs one read with the map, and the whole cluster chain without");
  (void)f_close(&appended);

  FIL small{};
  Check(f_open(&small, "SD:/small.img", FA_READ) == FR_OK && small.cltbl == nullptr && f_close(&small) == FR_OK, kName,
        "a file under 1 MiB gets no map");
}

void TestWrites() {
  constexpr unsigned kInside = kSectorBytes * 7;
  const std::array<BYTE, kSectorBytes> changed = PatternSector(kInside, true);
  FIL file{};
  UINT done = 0;
  Check(f_open(&file, "SD:/big.img", FA_READ | FA_WRITE) == FR_OK && f_lseek(&file, kInside) == FR_OK &&
            f_write(&file, changed.data(), kSectorBytes, &done) == FR_OK && done == kSectorBytes &&
            file.cltbl != nullptr && Reads(file, kInside, true) && Reads(file, kInside + kSectorBytes, false),
        kName, "a write inside the file keeps the map, and lands where it should");

  constexpr unsigned kMore = 3 * kSectorBytes;
  std::vector<BYTE> more(kMore);
  for (std::size_t index = 0; index < kMore; ++index) {
    more.at(index) = Pattern(kMapped + index);
  }
  Check(f_lseek(&file, kMapped) == FR_OK && f_write(&file, more.data(), kMore, &done) == FR_OK && done == kMore &&
            file.cltbl == nullptr && f_size(&file) == kMapped + kMore,
        kName, "a write past the end frees the map, and the file grows by all of it");
  Check(Reads(file, kMapped + kSectorBytes, false) && f_close(&file) == FR_OK, kName, "and what was written is read back");

  constexpr unsigned kPast = 8 * kSectorBytes;
  constexpr unsigned kGrown = kMapped + kMore + kPast;
  Check(f_open(&file, "SD:/big.img", FA_READ | FA_WRITE) == FR_OK && file.cltbl != nullptr &&
            f_lseek(&file, kGrown) == FR_OK && file.cltbl == nullptr && f_tell(&file) == kGrown &&
            f_size(&file) == kGrown,
        kName, "a seek past the end frees the map, and the file grows to it");
  Check(f_close(&file) == FR_OK && s_Blocks == 0, kName, "nothing is left of the maps");
}

}  // namespace

extern "C" {

DSTATUS disk_initialize(BYTE /*pdrv*/) { return 0; }

DSTATUS disk_status(BYTE /*pdrv*/) { return 0; }

DRESULT disk_read(BYTE /*pdrv*/, BYTE *buff, LBA_t sector, UINT count) {
  if (sector + count > kVolumeSectors) {
    return RES_PARERR;
  }
  ++s_SectorReads;
  std::memcpy(buff, &s_Volume.at(std::size_t{sector} * kSectorBytes), std::size_t{count} * kSectorBytes);
  return RES_OK;
}

DRESULT disk_write(BYTE /*pdrv*/, const BYTE *buff, LBA_t sector, UINT count) {
  if (sector + count > kVolumeSectors) {
    return RES_PARERR;
  }
  std::memcpy(&s_Volume.at(std::size_t{sector} * kSectorBytes), buff, std::size_t{count} * kSectorBytes);
  return RES_OK;
}

DRESULT disk_ioctl(BYTE /*pdrv*/, BYTE /*cmd*/, void * /*buff*/) { return RES_OK; }

void *ff_memalloc(UINT msize) {
  ++s_Blocks;
  return std::malloc(msize);  // NOLINT(cppcoreguidelines-no-malloc): FatFs gives it back with ff_memfree()
}

void ff_memfree(void *mblock) {
  if (mblock != nullptr) {
    --s_Blocks;
  }
  std::free(mblock);  // NOLINT(cppcoreguidelines-no-malloc): see ff_memalloc()
}

int ff_mutex_create(int /*vol*/) { return 1; }

void ff_mutex_delete(int /*vol*/) {}

int ff_mutex_take(int /*vol*/) { return 1; }

void ff_mutex_give(int /*vol*/) {}

DWORD get_fattime() { return 0; }

}  // extern "C"

int main() {
  Format();
  FATFS volume{};
  const bool written = f_mount(&volume, "SD:", 1) == FR_OK && WriteInterleaved("SD:/big.img", kMapped, "SD:/filler.img") &&
                       WriteWhole("SD:/small.img", kSmall);
  Check(written, kName, "a volume with a file in pieces and a small one");
  if (written) {
    TestMaps();
    TestWrites();
  }
  return prvsly::test::Finish();
}
