//
// fatfs_contiguous_write_test.cpp
//
// Tests of FatFs's writes across clusters (f_write() in addon/fatfs/ff.c) on a
// FAT16 volume in memory (tests/circle/stubs/fat16_volume.hpp), whose clusters
// are a sector each: one f_write() gives the whole sectors that land in
// clusters that follow each other on the volume to one disk_write(), for a
// file that grows, for one overwritten along its chain and for one overwritten
// through its cluster map; a file in pieces is written a piece at a time; a
// file that grows past another one's clusters goes on elsewhere; a volume that
// fills up takes what fits; and what was written is read back each time.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <ff.h>

#include <cstddef>
#include <vector>

#include "core/testing/check.hpp"
#include "tests/circle/stubs/fat16_volume.hpp"

namespace {

using prvsly::test::Check;

constexpr const char *kName = "FatFs contiguous writes";

constexpr unsigned kSectorBytes = prvsly::test::kFat16SectorBytes;  ///< A sector, which is a cluster here.
constexpr unsigned kGrownSectors = 512;      ///< The sectors of a file written in one call, 256 KiB.
constexpr unsigned kMappedBytes = 3 * 512 * 1024;  ///< A file that gets a cluster map as it is opened, 1.5 MiB.
constexpr unsigned kInsideSector = 16;       ///< Where an overwrite starts, in sectors from the file's start.
constexpr unsigned kOverwriteSectors = 64;   ///< The sectors of an overwrite.
constexpr unsigned kTailBytes = 100;         ///< Bytes of a write past its last whole sector.
constexpr unsigned kPieceSectors = 4;        ///< The sectors of each of two small files side by side.
constexpr unsigned kAppendSectors = 8;       ///< The sectors appended to the first of them.
constexpr unsigned kTooMuchBytes = 5 * 1024 * 1024;  ///< More than the volume holds, which is about 4 MiB.

/// @brief The byte a file holds at an offset.
/// @param offset The offset.
/// @param seed A number that tells two writes of one place apart.
/// @return The byte, which differs from sector to sector.
BYTE Pattern(std::size_t offset, unsigned seed) {
  return static_cast<BYTE>((offset * 7) + (offset / kSectorBytes) + seed);
}

/// @brief Bytes of the pattern.
/// @param offset The offset of the first.
/// @param bytes How many.
/// @param seed As for `Pattern()`.
/// @return The bytes.
std::vector<BYTE> PatternBytes(std::size_t offset, std::size_t bytes, unsigned seed) {
  std::vector<BYTE> data(bytes);
  for (std::size_t index = 0; index < bytes; ++index) {
    data.at(index) = Pattern(offset + index, seed);
  }
  return data;
}

/// @brief Writes bytes of the pattern into an open file with one `f_write()`.
/// @param file The file.
/// @param offset Where, which the call seeks to.
/// @param bytes How many.
/// @param seed As for `Pattern()`.
/// @return Whether all were written.
bool WriteAt(FIL &file, std::size_t offset, std::size_t bytes, unsigned seed) {
  const std::vector<BYTE> data = PatternBytes(offset, bytes, seed);
  UINT done = 0;
  return f_lseek(&file, static_cast<FSIZE_t>(offset)) == FR_OK && f_write(&file, data.data(), static_cast<UINT>(bytes), &done) == FR_OK &&
         done == bytes;
}

/// @brief Whether a file holds bytes of the pattern.
/// @param path The file.
/// @param offset Where they start.
/// @param bytes How many.
/// @param seed As for `Pattern()`.
/// @return True if it does.
bool Holds(const char *path, std::size_t offset, std::size_t bytes, unsigned seed) {
  FIL file{};
  std::vector<BYTE> data(bytes);
  UINT done = 0;
  const bool read = f_open(&file, path, FA_READ) == FR_OK && f_lseek(&file, static_cast<FSIZE_t>(offset)) == FR_OK &&
                    f_read(&file, data.data(), static_cast<UINT>(bytes), &done) == FR_OK && done == bytes;
  return f_close(&file) == FR_OK && read && data == PatternBytes(offset, bytes, seed);
}

/// @brief Writes a new file with one `f_write()`.
/// @param path The file.
/// @param bytes Its bytes.
/// @param seed As for `Pattern()`.
/// @return Whether it was written and closed.
bool WriteFile(const char *path, std::size_t bytes, unsigned seed) {
  FIL file{};
  return f_open(&file, path, FA_CREATE_ALWAYS | FA_WRITE) == FR_OK && WriteAt(file, 0, bytes, seed) &&
         f_close(&file) == FR_OK;
}

/// @brief Formats the volume and mounts it again, with FatFs's one object for it, which FatFs keeps while it is
///        mounted, so it lives as long as the program.
/// @return Whether it was mounted.
bool FreshVolume() {
  static FATFS volume{};
  prvsly::test::FormatFat16Volume();
  return f_mount(&volume, "SD:", 1) == FR_OK;
}

/// @brief A file that grows by one call takes one write for all its sectors, and the bytes past its last whole
///        sector land in the file as well.
void TestGrowing() {
  constexpr std::size_t kBytes = (std::size_t{kGrownSectors} * kSectorBytes) + kTailBytes;
  FIL file{};
  bool right = FreshVolume() && f_open(&file, "SD:/grown.img", FA_CREATE_ALWAYS | FA_WRITE) == FR_OK;
  prvsly::test::ForgetFat16Writes();
  right = right && WriteAt(file, 0, kBytes, 1);
  Check(right && prvsly::test::Fat16LargestWrite() == kGrownSectors, kName,
        "a file that grows by one call takes one write for all its whole sectors");
  Check(f_close(&file) == FR_OK && Holds("SD:/grown.img", 0, kBytes, 1), kName, "and holds what was written");
}

/// @brief An overwrite inside a file follows its chain with one write, and leaves the rest of the file as it was.
void TestOverwrite() {
  constexpr std::size_t kBytes = std::size_t{kGrownSectors} * kSectorBytes;
  constexpr std::size_t kInside = std::size_t{kInsideSector} * kSectorBytes;
  constexpr std::size_t kOverwrite = std::size_t{kOverwriteSectors} * kSectorBytes;
  FIL file{};
  bool right = FreshVolume() && WriteFile("SD:/chain.img", kBytes, 1) &&
               f_open(&file, "SD:/chain.img", FA_READ | FA_WRITE) == FR_OK && file.cltbl == nullptr;
  prvsly::test::ForgetFat16Writes();
  right = right && WriteAt(file, kInside, kOverwrite, 2);
  Check(right && prvsly::test::Fat16LargestWrite() == kOverwriteSectors, kName,
        "an overwrite inside a file follows its chain with one write");
  Check(f_close(&file) == FR_OK && Holds("SD:/chain.img", kInside, kOverwrite, 2) &&
            Holds("SD:/chain.img", 0, kInside, 1) &&
            Holds("SD:/chain.img", kInside + kOverwrite, kBytes - kInside - kOverwrite, 1),
        kName, "and the file holds it, with the rest as it was");
}

/// @brief An overwrite inside a file with a cluster map follows the map with one write.
void TestMapped() {
  constexpr std::size_t kInside = std::size_t{kInsideSector} * kSectorBytes;
  constexpr std::size_t kOverwrite = std::size_t{kOverwriteSectors} * kSectorBytes;
  FIL file{};
  bool right = FreshVolume() && WriteFile("SD:/mapped.img", kMappedBytes, 1) &&
               f_open(&file, "SD:/mapped.img", FA_READ | FA_WRITE) == FR_OK && file.cltbl != nullptr;
  prvsly::test::ForgetFat16Writes();
  right = right && WriteAt(file, kInside, kOverwrite, 3) && file.cltbl != nullptr;
  Check(right && prvsly::test::Fat16LargestWrite() == kOverwriteSectors, kName,
        "an overwrite inside a file with a cluster map follows the map with one write");
  Check(f_close(&file) == FR_OK && Holds("SD:/mapped.img", kInside, kOverwrite, 3) &&
            Holds("SD:/mapped.img", kInside + kOverwrite, kSectorBytes, 1),
        kName, "and the file holds it");
}

/// @brief A file in pieces, every other cluster of the volume, is written a piece at a time, and the file between
///        its pieces keeps its bytes.
void TestPieces() {
  constexpr std::size_t kBytes = std::size_t{kOverwriteSectors} * kSectorBytes;
  FIL file{};
  FIL filler{};
  bool right = FreshVolume() && f_open(&file, "SD:/pieces.img", FA_CREATE_ALWAYS | FA_WRITE) == FR_OK &&
               f_open(&filler, "SD:/filler.img", FA_CREATE_ALWAYS | FA_WRITE) == FR_OK;
  for (std::size_t offset = 0; offset < kBytes; offset += kSectorBytes) {
    right = right && WriteAt(file, offset, kSectorBytes, 1) && WriteAt(filler, offset, kSectorBytes, 4);
  }
  prvsly::test::ForgetFat16Writes();
  right = right && WriteAt(file, 0, kBytes, 5);
  Check(right && prvsly::test::Fat16LargestWrite() == 1 && prvsly::test::Fat16Writes() >= kOverwriteSectors, kName,
        "a file in pieces is written a piece at a time");
  Check(f_close(&file) == FR_OK && f_close(&filler) == FR_OK && Holds("SD:/pieces.img", 0, kBytes, 5) &&
            Holds("SD:/filler.img", 0, kBytes, 4),
        kName, "and holds what was written, with the file between its pieces as it was");
}

/// @brief A file that grows past the clusters of a file after it goes on in clusters elsewhere, with one write
///        there, and neither file loses a byte.
void TestGrowingPastAnother() {
  constexpr std::size_t kPiece = std::size_t{kPieceSectors} * kSectorBytes;
  constexpr std::size_t kAppend = std::size_t{kAppendSectors} * kSectorBytes;
  FIL file{};
  bool right = FreshVolume() && WriteFile("SD:/first.img", kPiece, 1) && WriteFile("SD:/second.img", kPiece, 6) &&
               f_open(&file, "SD:/first.img", FA_READ | FA_WRITE) == FR_OK;
  prvsly::test::ForgetFat16Writes();
  right = right && WriteAt(file, kPiece, kAppend, 1);
  Check(right && prvsly::test::Fat16LargestWrite() == kAppendSectors, kName,
        "a file that grows past another file's clusters goes on elsewhere with one write");
  Check(f_close(&file) == FR_OK && Holds("SD:/first.img", 0, kPiece + kAppend, 1) &&
            Holds("SD:/second.img", 0, kPiece, 6),
        kName, "and neither file loses a byte");
}

/// @brief A write of more than the volume holds takes what fits, and the file holds that.
void TestFull() {
  FIL file{};
  const std::vector<BYTE> data = PatternBytes(0, kTooMuchBytes, 7);
  UINT done = 0;
  const bool right = FreshVolume() && f_open(&file, "SD:/full.img", FA_CREATE_ALWAYS | FA_WRITE) == FR_OK &&
                     f_write(&file, data.data(), kTooMuchBytes, &done) == FR_OK && done > 0 && done < kTooMuchBytes;
  DWORD free_clusters = 1;
  FATFS *mounted = nullptr;
  Check(right && f_close(&file) == FR_OK && f_getfree("SD:", &free_clusters, &mounted) == FR_OK && free_clusters == 0,
        kName, "a write of more than the volume holds takes what fits");
  Check(Holds("SD:/full.img", 0, done, 7), kName, "and the file holds that");
}

}  // namespace

int main() {
  TestGrowing();
  TestOverwrite();
  TestMapped();
  TestPieces();
  TestGrowingPastAnother();
  TestFull();
  return prvsly::test::Finish();
}
