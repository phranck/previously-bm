/**
 * @file glue_test.cpp
 * @brief Runs circle-newlib's real glue and FatFs on the host: seeks, reads and writes beyond 2 GiB,
 *        and a close and a read of standard input that stay out of Circle's scheduler.
 *
 * The FAT32 volume is generated one sector at a time. Its contiguous test file is larger than
 * 2 GiB without requiring an image of that size on the host.
 */

#include <ff.h>

#include <diskio.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <limits>
#include <sys/types.h>
#include <unistd.h>

#include "core/testing/check.hpp"
#include "patches/circle-newlib/stubs/circle/stub.hpp"

extern "C" {
/**
 * @brief Opens a file through circle-newlib.
 * @param path The FatFs path.
 * @param flags The host's `O_*` flags.
 * @param mode The creation mode, unused for an existing file.
 * @return The file descriptor, or `-1` on failure.
 */
int _open(char *path, int flags, int mode);

/**
 * @brief Seeks through circle-newlib with newlib's 64-bit offset contract.
 * @param fildes The file descriptor.
 * @param offset The signed byte offset.
 * @param whence `SEEK_SET`, `SEEK_CUR` or `SEEK_END`.
 * @return The new position, or a 64-bit `-1` on failure.
 */
off_t _lseek(int fildes, off_t offset, int whence);

/**
 * @brief Reads through circle-newlib.
 * @param fildes The file descriptor.
 * @param buffer The destination.
 * @param count The byte count.
 * @return The bytes read, or `-1` on failure.
 */
int _read(int fildes, char *buffer, int count);

/**
 * @brief Writes through circle-newlib.
 * @param fildes The file descriptor.
 * @param buffer The source.
 * @param count The byte count.
 * @return The bytes written, or `-1` on failure.
 */
int _write(int fildes, char *buffer, int count);

/**
 * @brief Closes through circle-newlib.
 * @param fildes The file descriptor.
 * @return `0` on success, or `-1` on failure.
 */
int _close(int fildes);
}

/**
 * @brief Makes a console circle-newlib's standard input, output and error, as the kernel does at its start.
 * @param rConsole The console, which the glue keeps; called once, before the first file is opened.
 */
void CGlueStdioInit(CConsole &rConsole);

namespace {

using prvsly::test::Check;

/** @brief The test program's name in its check output. */
constexpr const char *kName = "circle-newlib glue";
/** @brief The bytes in every FAT32 sector. */
constexpr DWORD kSectorBytes = 512;
/** @brief The sectors in every cluster, making a cluster 32 KiB. */
constexpr DWORD kClusterSectors = 64;
/** @brief The sectors reserved before the FAT. */
constexpr DWORD kReservedSectors = 32;
/** @brief The FAT count on the generated volume. */
constexpr DWORD kFatCount = 1;
/** @brief The bytes in one FAT32 entry. */
constexpr DWORD kFatEntryBytes = 4;
/** @brief The FAT32 entries in one sector. */
constexpr DWORD kFatEntriesPerSector = kSectorBytes / kFatEntryBytes;
/** @brief The root directory's fixed cluster. */
constexpr DWORD kRootCluster = 2;
/** @brief The test file's first cluster. */
constexpr DWORD kFileFirstCluster = 3;
/** @brief The clusters the contiguous test file occupies. */
constexpr DWORD kFileClusters = 65537;
/** @brief The volume's clusters, including the root directory. */
constexpr DWORD kVolumeClusters = kFileClusters + 1;
/** @brief The FAT entries for every cluster and the two reserved entries. */
constexpr DWORD kFatEntries = kVolumeClusters + 2;
/** @brief The sectors holding the generated FAT. */
constexpr DWORD kFatSectors = (kFatEntries + kFatEntriesPerSector - 1) / kFatEntriesPerSector;
/** @brief The first sector of the root directory cluster. */
constexpr LBA_t kDataBaseSector = kReservedSectors + (kFatCount * kFatSectors);
/** @brief The first sector of the contiguous test file. */
constexpr LBA_t kFileFirstSector = kDataBaseSector + kClusterSectors;
/** @brief The sectors on the generated volume. */
constexpr LBA_t kVolumeSectors = kDataBaseSector + (kVolumeClusters * kClusterSectors);
/** @brief The last cluster occupied by the test file. */
constexpr DWORD kFileLastCluster = kFileFirstCluster + kFileClusters - 1;
/** @brief The FAT32 end-of-chain marker. */
constexpr DWORD kFatEndOfChain = 0x0FFFFFFF;
/** @brief The FAT's first entry, including the media byte. */
constexpr DWORD kFatMediaEntry = 0x0FFFFFF8;
/** @brief The test file's size, which is above 2 GiB. */
constexpr FSIZE_t kFileSize = static_cast<FSIZE_t>(0x80001200ULL);
/** @brief A seek destination above 2 GiB whose low 32 bits are positive. */
constexpr off_t kSeekOffset = static_cast<off_t>(0x80001000ULL);
/** @brief The bytes compared or changed in each data check. */
constexpr std::size_t kPatternBytes = 16;
/** @brief The multiplier that varies the generated file pattern. */
constexpr std::uint64_t kPatternMultiplier = 7;
/** @brief The first value in the write pattern. */
constexpr std::uint8_t kWritePatternFirst = 0x40;
/** @brief The bits in a byte. */
constexpr unsigned kByteBits = 8;
/** @brief The bytes in a 32-bit field. */
constexpr std::size_t kDwordBytes = 4;
/** @brief The offset of `BPB_BytsPerSec`. */
constexpr std::size_t kBootBytesPerSectorOffset = 11;
/** @brief The offset of `BPB_SecPerClus`. */
constexpr std::size_t kBootSectorsPerClusterOffset = 13;
/** @brief The offset of `BPB_RsvdSecCnt`. */
constexpr std::size_t kBootReservedSectorsOffset = 14;
/** @brief The offset of `BPB_NumFATs`. */
constexpr std::size_t kBootFatCountOffset = 16;
/** @brief The offset of `BPB_RootEntCnt`. */
constexpr std::size_t kBootRootEntriesOffset = 17;
/** @brief The offset of `BPB_TotSec16`. */
constexpr std::size_t kBootTotalSectors16Offset = 19;
/** @brief The offset of `BPB_Media`. */
constexpr std::size_t kBootMediaOffset = 21;
/** @brief The offset of `BPB_FATSz16`. */
constexpr std::size_t kBootFatSectors16Offset = 22;
/** @brief The offset of `BPB_TotSec32`. */
constexpr std::size_t kBootTotalSectors32Offset = 32;
/** @brief The offset of `BPB_FATSz32`. */
constexpr std::size_t kBootFatSectors32Offset = 36;
/** @brief The offset of `BPB_FSRoot`. */
constexpr std::size_t kBootRootClusterOffset = 44;
/** @brief The offset of `BS_FilSysType32`. */
constexpr std::size_t kBootFileSystemTypeOffset = 82;
/** @brief The FAT32 identifier at `BS_FilSysType32`. */
constexpr std::array<BYTE, 8> kBootFileSystemType = {'F', 'A', 'T', '3', '2', ' ', ' ', ' '};
/** @brief The offset of the boot sector's trailing signature. */
constexpr std::size_t kBootSignatureOffset = 510;
/** @brief The boot sector's trailing signature. */
constexpr unsigned kBootSignature = 0xAA55;
/** @brief A valid short jump opcode at `BS_JmpBoot`. */
constexpr BYTE kBootJump = 0xEB;
/** @brief The FAT32 media descriptor. */
constexpr BYTE kMediaDescriptor = 0xF8;
/** @brief The directory entry's archive attribute. */
constexpr BYTE kDirectoryArchive = 0x20;
/** @brief The offset of a directory entry's attributes. */
constexpr std::size_t kDirectoryAttributesOffset = 11;
/** @brief The offset of a directory entry's high cluster word. */
constexpr std::size_t kDirectoryClusterHighOffset = 20;
/** @brief The offset of a directory entry's low cluster word. */
constexpr std::size_t kDirectoryClusterLowOffset = 26;
/** @brief The offset of a directory entry's file size. */
constexpr std::size_t kDirectoryFileSizeOffset = 28;
/** @brief The reads of standard input that find no input before one does: `3`, so the read has to wait. */
constexpr unsigned kEmptyConsoleReads = 3;
/** @brief The test file's 8.3 directory name. */
constexpr std::array<BYTE, 11> kDirectoryName = {'B', 'I', 'G', ' ', ' ', ' ', ' ', ' ', 'I', 'M', 'G'};

/** @brief One generated or written sector. */
using Sector = std::array<BYTE, kSectorBytes>;

/** @brief Whether a data sector has been written through the glue. */
bool s_hasWrittenSector = false;
/** @brief The most recently written data sector's LBA. */
LBA_t s_writtenLba = 0;
/** @brief The most recently written data sector's bytes, zero initialized. */
Sector s_writtenSector{};

/**
 * @brief Writes a little-endian 16-bit field.
 * @param sector The sector being generated.
 * @param at The field's first byte.
 * @param value The field's value.
 */
void Put16(BYTE *sector, std::size_t at, unsigned value) {
  sector[at] = static_cast<BYTE>(value);
  sector[at + 1] = static_cast<BYTE>(value >> kByteBits);
}

/**
 * @brief Writes a little-endian 32-bit field.
 * @param sector The sector being generated.
 * @param at The field's first byte.
 * @param value The field's value.
 */
void Put32(BYTE *sector, std::size_t at, DWORD value) {
  for (std::size_t index = 0; index < kDwordBytes; ++index) {
    sector[at + index] = static_cast<BYTE>(value >> (index * kByteBits));
  }
}

/** @brief The byte in the test file at an absolute offset. */
BYTE Pattern(std::uint64_t offset) {
  return static_cast<BYTE>((offset * kPatternMultiplier) + (offset / kSectorBytes));
}

/** @brief Fills the FAT32 boot sector. */
void FillBoot(Sector &sector) {
  sector.at(0) = kBootJump;
  Put16(sector.data(), kBootBytesPerSectorOffset, kSectorBytes);
  sector.at(kBootSectorsPerClusterOffset) = static_cast<BYTE>(kClusterSectors);
  Put16(sector.data(), kBootReservedSectorsOffset, kReservedSectors);
  sector.at(kBootFatCountOffset) = static_cast<BYTE>(kFatCount);
  Put16(sector.data(), kBootRootEntriesOffset, 0);
  Put16(sector.data(), kBootTotalSectors16Offset, 0);
  sector.at(kBootMediaOffset) = kMediaDescriptor;
  Put16(sector.data(), kBootFatSectors16Offset, 0);
  Put32(sector.data(), kBootTotalSectors32Offset, kVolumeSectors);
  Put32(sector.data(), kBootFatSectors32Offset, kFatSectors);
  Put32(sector.data(), kBootRootClusterOffset, kRootCluster);
  std::ranges::copy(kBootFileSystemType, sector.begin() + kBootFileSystemTypeOffset);
  Put16(sector.data(), kBootSignatureOffset, kBootSignature);
}

/**
 * @brief Fills one FAT sector with the root's and file's contiguous chains.
 * @param sector The sector being generated.
 * @param lba Its LBA.
 */
void FillFat(Sector &sector, LBA_t lba) {
  const DWORD firstEntry = static_cast<DWORD>(lba - kReservedSectors) * kFatEntriesPerSector;
  for (DWORD index = 0; index < kFatEntriesPerSector; ++index) {
    const DWORD entry = firstEntry + index;
    DWORD value = 0;
    if (entry == 0) {
      value = kFatMediaEntry;
    } else if (entry == 1 || entry == kRootCluster || entry == kFileLastCluster) {
      value = kFatEndOfChain;
    } else if (entry >= kFileFirstCluster && entry < kFileLastCluster) {
      value = entry + 1;
    }
    Put32(sector.data(), static_cast<std::size_t>(index) * kFatEntryBytes, value);
  }
}

/**
 * @brief Fills one root directory sector with the test file's entry.
 * @param sector The sector being generated.
 * @param lba Its LBA.
 */
void FillRoot(Sector &sector, LBA_t lba) {
  if (lba != kDataBaseSector) {
    return;
  }
  std::ranges::copy(kDirectoryName, sector.begin());
  sector.at(kDirectoryAttributesOffset) = kDirectoryArchive;
  Put16(sector.data(), kDirectoryClusterHighOffset, 0);
  Put16(sector.data(), kDirectoryClusterLowOffset, kFileFirstCluster);
  Put32(sector.data(), kDirectoryFileSizeOffset, kFileSize);
}

/**
 * @brief Fills one file data sector with its absolute-offset pattern.
 * @param sector The sector being generated.
 * @param lba Its LBA.
 */
void FillData(Sector &sector, LBA_t lba) {
  const std::uint64_t offset = static_cast<std::uint64_t>(lba - kFileFirstSector) * kSectorBytes;
  for (std::size_t index = 0; index < kSectorBytes; ++index) {
    sector.at(index) = Pattern(offset + index);
  }
}

/** @brief The expected bytes at an absolute file offset. */
std::array<char, kPatternBytes> ExpectedPattern(off_t offset) {
  std::array<char, kPatternBytes> expected{};
  for (std::size_t index = 0; index < expected.size(); ++index) {
    expected.at(index) = static_cast<char>(Pattern(static_cast<std::uint64_t>(offset) + index));
  }
  return expected;
}

/** @brief Checks an absolute seek and a read of the file's known pattern. */
void TestRead(int fildes) {
  const off_t positioned = _lseek(fildes, kSeekOffset, SEEK_SET);
  Check(positioned == kSeekOffset, kName, "an absolute seek returns the full offset above 2 GiB");
  std::array<char, kPatternBytes> actual{};
  const int read = _read(fildes, actual.data(), static_cast<int>(actual.size()));
  Check(read == static_cast<int>(actual.size()) && actual == ExpectedPattern(kSeekOffset), kName,
        "a read after that seek returns the pattern at the requested offset");
}

/** @brief Checks seeks relative to the current position and file end. */
void TestRelativeSeeks(int fildes) {
  const off_t absolute = _lseek(fildes, kSeekOffset, SEEK_SET);
  const off_t relative = _lseek(fildes, kSectorBytes, SEEK_CUR);
  Check(absolute == kSeekOffset && relative == kSeekOffset + kSectorBytes, kName,
        "a relative seek keeps all 64 bits of the current position");
  Check(_lseek(fildes, 0, SEEK_END) == static_cast<off_t>(kFileSize), kName,
        "a seek to the end returns the file's size above 2 GiB");
}

/** @brief Checks that a position beyond FAT32's range is refused. */
void TestTooLarge(int fildes) {
  errno = 0;
  const off_t tooLarge = static_cast<off_t>(std::numeric_limits<FSIZE_t>::max()) + 1;
  Check(_lseek(fildes, tooLarge, SEEK_SET) == static_cast<off_t>(-1) && errno == EINVAL, kName,
        "a position FatFs cannot hold returns a 64-bit -1 with EINVAL");
}

/** @brief Checks that a write beyond 2 GiB reaches the requested sector. */
void TestWrite(int fildes) {
  std::array<char, kPatternBytes> written{};
  for (std::size_t index = 0; index < written.size(); ++index) {
    written.at(index) = static_cast<char>(kWritePatternFirst + index);
  }
  const off_t positioned = _lseek(fildes, kSeekOffset, SEEK_SET);
  const int result = _write(fildes, written.data(), static_cast<int>(written.size()));
  const int synced = fsync(fildes);
  const LBA_t expectedLba = kFileFirstSector + static_cast<LBA_t>(static_cast<std::uint64_t>(kSeekOffset) / kSectorBytes);
  const bool bytesMatch = std::equal(written.begin(), written.end(), s_writtenSector.begin());
  Check(positioned == kSeekOffset && result == static_cast<int>(written.size()) && synced == 0 && s_hasWrittenSector &&
            s_writtenLba == expectedLba && bytesMatch,
        kName, "a write after that seek lands in the requested sector");
}

/**
 * @brief Checks that a close succeeds and stays out of Circle's scheduler.
 *
 * On the Pi the emulator closes its files on core 1, and only core 0 may enter the scheduler.
 *
 * @param fildes The open file descriptor, which is closed afterwards.
 */
void TestClose(int fildes) {
  const unsigned yieldsBefore = CScheduler::Get()->Yields();
  Check(_close(fildes) == 0, kName, "the test file closes");
  Check(CScheduler::Get()->Yields() == yieldsBefore, kName, "a close does not enter Circle's scheduler");
}

/**
 * @brief Checks that a read of standard input waits for its byte without Circle's scheduler and without USB plug and play.
 *
 * On the Pi the emulator's debugger reads standard input on core 1, and both belong to core 0.
 *
 * @param console The console behind standard input.
 */
void TestConsoleRead(CConsole &console) {
  console.SetEmptyReads(kEmptyConsoleReads);
  const unsigned yieldsBefore = CScheduler::Get()->Yields();
  const unsigned usbUpdatesBefore = CUSBHCIDevice::Get()->Updates();
  const unsigned consoleUpdatesBefore = console.PlugAndPlayUpdates();
  char input = '\0';
  const int read = _read(STDIN_FILENO, &input, 1);
  Check(read == 1 && input == kConsoleInput, kName, "a read of standard input waits for the console's byte");
  Check(CScheduler::Get()->Yields() == yieldsBefore, kName, "a read of standard input does not enter Circle's scheduler");
  Check(CUSBHCIDevice::Get()->Updates() == usbUpdatesBefore && console.PlugAndPlayUpdates() == consoleUpdatesBefore, kName,
        "a read of standard input does not update USB plug and play");
}

}  // namespace

extern "C" {

/** @brief The generated disk is always available. */
DSTATUS disk_initialize(BYTE /*pdrv*/) { return 0; }

/** @brief The generated disk is always ready. */
DSTATUS disk_status(BYTE /*pdrv*/) { return 0; }

/** @brief Reads generated or previously written sectors. */
DRESULT disk_read(BYTE /*pdrv*/, BYTE *buff, LBA_t sector, UINT count) {
  if (sector >= kVolumeSectors || count > kVolumeSectors - sector) {
    return RES_PARERR;
  }
  for (UINT index = 0; index < count; ++index) {
    const LBA_t lba = sector + index;
    Sector generated{};
    if (s_hasWrittenSector && lba == s_writtenLba) {
      generated = s_writtenSector;
    } else if (lba == 0) {
      FillBoot(generated);
    } else if (lba >= kReservedSectors && lba < kDataBaseSector) {
      FillFat(generated, lba);
    } else if (lba >= kDataBaseSector && lba < kFileFirstSector) {
      FillRoot(generated, lba);
    } else if (lba >= kFileFirstSector && lba < kFileFirstSector + (kFileClusters * kClusterSectors)) {
      FillData(generated, lba);
    }
    std::copy(generated.begin(), generated.end(), buff + (static_cast<std::size_t>(index) * kSectorBytes));
  }
  return RES_OK;
}

/** @brief Captures writes to file data and accepts metadata writes. */
DRESULT disk_write(BYTE /*pdrv*/, const BYTE *buff, LBA_t sector, UINT count) {
  if (sector >= kVolumeSectors || count > kVolumeSectors - sector) {
    return RES_PARERR;
  }
  for (UINT index = 0; index < count; ++index) {
    const LBA_t lba = sector + index;
    if (lba >= kFileFirstSector && lba < kFileFirstSector + (kFileClusters * kClusterSectors)) {
      s_hasWrittenSector = true;
      s_writtenLba = lba;
      std::copy_n(buff + (static_cast<std::size_t>(index) * kSectorBytes), kSectorBytes, s_writtenSector.begin());
    }
  }
  return RES_OK;
}

/** @brief The generated disk needs no control commands. */
DRESULT disk_ioctl(BYTE /*pdrv*/, BYTE /*cmd*/, void * /*buff*/) { return RES_OK; }

/** @brief Allocates FatFs's cluster map on the host. */
void *ff_memalloc(UINT msize) {
  return std::malloc(msize);  // NOLINT(cppcoreguidelines-no-malloc): FatFs releases it with ff_memfree().
}

/** @brief Frees FatFs's cluster map on the host. */
void ff_memfree(void *mblock) {
  std::free(mblock);  // NOLINT(cppcoreguidelines-no-malloc): This pairs with ff_memalloc().
}

/** @brief The single-threaded test needs no mutex. */
int ff_mutex_create(int /*vol*/) { return 1; }

/** @brief The single-threaded test has no mutex to delete. */
void ff_mutex_delete(int /*vol*/) {}

/** @brief The single-threaded test always takes its nominal mutex. */
int ff_mutex_take(int /*vol*/) { return 1; }

/** @brief The single-threaded test has no mutex to release. */
void ff_mutex_give(int /*vol*/) {}

/** @brief The generated directory entry needs no real timestamp. */
DWORD get_fattime() { return 0; }

}  // extern "C"

/** @brief Runs the checks of circle-newlib's glue. */
int main() {
  // The console first, as on the Pi: the glue takes it only while no file is open.
  static CConsole console;
  CGlueStdioInit(console);
  TestConsoleRead(console);
  FATFS volume{};
  const FRESULT mounted = f_mount(&volume, "SD:", 1);
  Check(mounted == FR_OK, kName, "the generated FAT32 volume mounts");
  char path[] = "SD:/big.img";
  const int fildes = _open(path, O_RDWR, 0);
  Check(fildes >= 0, kName, "the file larger than 2 GiB opens through the glue");
  if (fildes >= 0) {
    TestRead(fildes);
    TestRelativeSeeks(fildes);
    TestTooLarge(fildes);
    TestWrite(fildes);
    TestClose(fildes);
  }
  return prvsly::test::Finish();
}
