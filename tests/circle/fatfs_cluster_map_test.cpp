//
// fatfs_cluster_map_test.cpp
//
// Tests of the cluster map FatFs makes for a big file as it is opened
// on a FAT16 volume in memory (tests/circle/stubs/fat16_volume.hpp): a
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

#include <algorithm>
#include <array>
#include <cstddef>
#include <vector>

#include "core/testing/check.hpp"
#include "tests/circle/stubs/fat16_volume.hpp"

namespace {

using prvsly::test::Check;

constexpr const char *kName = "FatFs cluster map";

constexpr unsigned kSectorBytes = prvsly::test::kFat16SectorBytes;  ///< A sector, which is a cluster here.
constexpr unsigned kMapped = 3 * 512 * 1024;    ///< A file the map is made for, 1.5 MiB.
constexpr unsigned kSmall = 512 * 1024;         ///< A file too small for one.
constexpr DWORD kMapFirstItems = 64;            ///< The items a map gets first (CLMT_FIRST_ITEMS).
constexpr unsigned kWholeChainReads = 10;       ///< Fewer FAT sector reads than the big file's chain takes.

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
  const unsigned before = prvsly::test::Fat16SectorReads();
  (void)Reads(file, kMapped - (2 * kSectorBytes), false);
  return prvsly::test::Fat16SectorReads() - before;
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
  Check(f_close(&file) == FR_OK && file.cltbl == nullptr && prvsly::test::Fat16HeldBlocks() == 0, kName, "closing the file frees its map");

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
  Check(f_close(&file) == FR_OK && prvsly::test::Fat16HeldBlocks() == 0, kName, "nothing is left of the maps");
}

}  // namespace

int main() {
  prvsly::test::FormatFat16Volume();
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
