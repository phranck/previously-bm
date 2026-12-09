//
// fatfs_read_ahead_test.cpp
//
// Tests of Circle's FatFs disk I/O (`addon/fatfs/diskio.cpp` in the pinned
// integration). The real `diskio.cpp` is built once with its option
// `FATFS_READ_AHEAD`, for `fatfs_read_ahead_test`, and once without, for
// `fatfs_read_ahead_off_test`. The test calls its `disk_read()`,
// `disk_write()`, `disk_initialize()` and `disk_ioctl()`, which find a card of
// the test's own as `"emmc1"` through Circle's device name service.
//
// With the option, a run of small reads, each starting within or right after
// the one before, costs the card one command for each read-ahead, which reads
// 8 KByte at first and twice as much each time, up to 64 KByte. Reads here
// and there cost one command each. The data read is the card's after writes
// that partly overlap the buffer, after a failed write, after
// `disk_initialize()` and after `CTRL_EJECT`, at the card's end, and for reads
// that straddle the buffer's end. A bad sector ahead of the reads fails one
// read-ahead for the whole run, and a bad sector in the requested range
// costs two failed reads. A drive whose buffer the heap cannot give reads
// every sector from the card and logs one warning, until `disk_initialize()`
// tries again. Without the option, every read is one command for exactly the
// sectors it asks for. With and without it, a write reaches a card in commands
// of up to 16 MByte and a USB drive in commands of up to 64 KByte.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/device.h>
#include <circle/devicenameservice.h>
#include <circle/logger.h>
#include <circle/memory.h>
// ff.h declares the types diskio.h uses.
#include <ff.h>
#include <diskio.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

#include "core/testing/check.hpp"

namespace {

/// @brief Whether the heap fails: `false` at the start, `true` while a check
/// makes it fail.
bool s_heap_fails = false;

}  // namespace

/**
 * @brief The heap a drive's read-ahead buffer comes from.
 * @param size The bytes to allocate.
 * @param type The heap, which the test does not tell apart.
 * @return The block; `0` while `s_heap_fails` is `true`. A drive keeps its
 * block for good, as `diskio.cpp` does, so none is given back.
 */
void *CMemorySystem::HeapAllocate(size_t size, [[maybe_unused]] int type) {
  if (s_heap_fails) {
    return nullptr;
  }
  return std::malloc(size);  // NOLINT(cppcoreguidelines-no-malloc): the heap gives raw blocks, as Circle's does
}

namespace {

using prvsly::test::Check;

/// @brief Whether `diskio.cpp` is built with `FATFS_READ_AHEAD`, as the test is:
/// `true` for `fatfs_read_ahead_test`, `false` for `fatfs_read_ahead_off_test`.
#ifdef FATFS_READ_AHEAD
constexpr bool kReadAhead = true;
#else
constexpr bool kReadAhead = false;
#endif

/// @brief The name the checks print, by whether the option is on.
constexpr const char *kName = kReadAhead ? "FatFs read-ahead" : "FatFs without read-ahead";

/// @brief FatFs's physical drive that `diskio.cpp` maps to `kCardName`: `0`.
constexpr BYTE kDrive = 0;

/// @brief The device name `diskio.cpp` looks up for drive 0: `"emmc1"`.
constexpr const char *kCardName = "emmc1";

/// @brief A second physical drive: `1`, whose read-ahead only the check of a
/// failing heap uses, so its buffer is not allocated before that check.
constexpr BYTE kSecondDrive = 1;

/// @brief The device name `diskio.cpp` looks up for drive 1: `"emmc2"`.
constexpr const char *kSecondCardName = "emmc2";

/// @brief Bytes in a sector: FatFs's `FF_MIN_SS`, which `diskio.cpp` reads
/// and writes in.
constexpr std::size_t kSectorSize = FF_MIN_SS;

/// @brief The first read-ahead of a run, in bytes: `0x2000`, 8 KByte, as the
/// comment of `FATFS_READ_AHEAD` in `diskio.cpp` says, whose
/// `READ_AHEAD_FIRST_SIZE` holds it.
constexpr std::size_t kFirstBytes = 0x2000;

/// @brief A drive's buffer and its largest read-ahead, in bytes: `0x10000`,
/// 64 KByte, `READ_AHEAD_SIZE` in `diskio.cpp`.
constexpr std::size_t kBufferBytes = 0x10000;

/// @brief The smallest read, in bytes, that the buffer does not hold and that
/// goes to the card directly although it follows the one before: `0x2000`,
/// 8 KByte, `READ_AHEAD_DIRECT_SIZE` in `diskio.cpp`.
constexpr std::size_t kDirectBytes = 0x2000;

/// @brief `kFirstBytes` in sectors.
constexpr unsigned kFirstSectors = static_cast<unsigned>(kFirstBytes / kSectorSize);

/// @brief `kBufferBytes` in sectors.
constexpr unsigned kBufferSectors = static_cast<unsigned>(kBufferBytes / kSectorSize);

/// @brief `kDirectBytes` in sectors.
constexpr unsigned kDirectSectors = static_cast<unsigned>(kDirectBytes / kSectorSize);

/// @brief The card's sectors: `1000`, room for a run and its read-aheads.
constexpr std::uint64_t kCardSectors = 1000;

/// @brief Where a run of reads starts: sector `100`.
constexpr LBA_t kRunStart = 100;

/// @brief Where a second run starts, far from `kRunStart`: sector `600`.
constexpr LBA_t kElsewhere = 600;

/// @brief A run of reads longer than three of the largest read-aheads.
constexpr unsigned kRun = (3 * kBufferSectors) + 10;

/// @brief Bytes a misaligned buffer starts after an aligned one: `1`, so
/// `diskio.cpp` takes the path for buffers that are not word aligned.
constexpr std::size_t kMisalign = 1;

/// @brief How many of the read-aheads a run needs to cover a number of
/// sectors after its first read, as the read-ahead grows: the first reads
/// `kFirstSectors`, each after it twice the one before, up to `kBufferSectors`.
/// @param sectors The sectors after the first read.
/// @param overlap The sectors each read-ahead after the first reads again,
/// which the read that started it held already: `0` for single-sector reads,
/// `1` for reads of two sectors that start a sector apart.
/// @return The read-aheads.
unsigned ReadAheadsFor(unsigned sectors, unsigned overlap) {
  unsigned read_aheads = 0;
  unsigned covered = 0;
  unsigned window = kFirstSectors;
  while (covered < sectors) {
    covered += read_aheads == 0 ? window : window - overlap;
    ++read_aheads;
    window = std::min(window * 2, kBufferSectors);
  }
  return read_aheads;
}

/// @brief A card in memory, which `diskio.cpp` reads and writes as a Circle
/// block device. Each sector is filled with a byte of its own. The card
/// counts the commands it is given, and fails reads of a bad sector and,
/// when told to, writes.
class FakeCard : public CDevice {
 public:
  /// @brief A card of `sectors` sectors, each filled with its `Mark()`.
  /// @param sectors Its sectors: `kCardSectors` by default.
  explicit FakeCard(std::uint64_t sectors = kCardSectors) : data_(sectors * kSectorSize) {
    for (std::uint64_t sector = 0; sector < sectors; ++sector) {
      Set(sector, Mark(sector));
    }
  }

  /// @brief The byte a sector is filled with at first.
  /// @param sector The sector.
  /// @return Its byte.
  static std::uint8_t Mark(std::uint64_t sector) { return static_cast<std::uint8_t>((sector * 7) + 1); }

  /// @brief Fills a sector with a byte, as a write that bypasses `diskio.cpp`
  /// does.
  /// @param sector The sector.
  /// @param value The byte.
  void Set(std::uint64_t sector, std::uint8_t value) {
    std::memset(data_.data() + (sector * kSectorSize), value, kSectorSize);
  }

  /// @brief The byte a sector holds now.
  /// @param sector The sector.
  /// @return Its first byte, which is the byte of all of it.
  std::uint8_t Byte(std::uint64_t sector) const { return data_[sector * kSectorSize]; }

  /// @brief One read command from the sector `Seek()` set: counts it, and
  /// fails it if it reaches past the card's end or covers `bad_sector`.
  /// @param buffer Where the sectors go.
  /// @param count The bytes, whole sectors.
  /// @return `count`, or `-1` if the read fails.
  int Read(void *buffer, size_t count) override {
    const std::uint64_t first = position_ / kSectorSize;
    const auto sectors = static_cast<unsigned>(count / kSectorSize);
    ++reads;
    last_first = first;
    last_count = sectors;
    largest = std::max(largest, sectors);
    sectors_read += sectors;
    if (position_ + count > data_.size()) {
      ++past_end;
      return -1;
    }
    if (bad_sector.has_value() && *bad_sector >= first && *bad_sector < first + sectors) {
      ++failed_reads;
      return -1;
    }
    std::memcpy(buffer, data_.data() + position_, count);
    position_ += count;
    return static_cast<int>(count);
  }

  /// @brief One write command from the sector `Seek()` set: counts it and
  /// takes the data. With `write_fails` it reports a failure after taking the
  /// data, as a card does that fails after writing some of the sectors.
  /// @param buffer The sectors.
  /// @param count The bytes, whole sectors.
  /// @return `count`, or `-1` with `write_fails`.
  int Write(const void *buffer, size_t count) override {
    ++writes;
    largest_write = std::max(largest_write, static_cast<unsigned>(count / kSectorSize));
    std::memcpy(data_.data() + position_, buffer, count);
    position_ += count;
    return write_fails ? -1 : static_cast<int>(count);
  }

  /// @brief Sets where the next command starts.
  /// @param offset The byte offset, a whole sector.
  /// @return offset.
  u64 Seek(u64 offset) override {
    position_ = offset;
    return offset;
  }

  /// @brief The card's size, which `diskio.cpp` clamps its read-aheads to.
  /// @return kCardSectors sectors in bytes.
  u64 GetSize() const override { return data_.size(); }

  /// @brief Ejects the card, as `CTRL_EJECT` asks.
  /// @return `TRUE`.
  boolean RemoveDevice() override {
    removed = true;
    return TRUE;
  }

  unsigned reads = 0;                       ///< The read commands, failed ones included.
  unsigned writes = 0;                      ///< The write commands, failed ones included.
  unsigned largest_write = 0;               ///< The most sectors one write command held.
  unsigned sectors_read = 0;                ///< The sectors all read commands asked for.
  unsigned largest = 0;                     ///< The most sectors one read command asked for.
  std::uint64_t last_first = 0;             ///< The first sector of the last read command.
  unsigned last_count = 0;                  ///< The sectors of the last read command.
  unsigned failed_reads = 0;                ///< The read commands that covered `bad_sector`.
  unsigned past_end = 0;                    ///< The read commands that reached past the card's end.
  std::optional<std::uint64_t> bad_sector;  ///< A sector every read of it fails; none at first.
  bool write_fails = false;                 ///< Whether a write reports a failure; `false` at first.
  bool removed = false;                     ///< Whether `RemoveDevice()` was called; `false` at first.

 private:
  std::vector<std::uint8_t> data_;  ///< The sectors.
  std::uint64_t position_ = 0;      ///< Where the next command starts, in bytes; `0` at first.
};

/// @brief A card that `diskio.cpp` finds as a drive while this object lives,
/// set up with `disk_initialize()`. The card must outlive it: when the card
/// goes, Circle calls `diskio.cpp`'s removal handler, as on a real removal.
class Drive {
 public:
  /// @brief Registers the card under the drive's device name and sets the
  /// drive up.
  /// @param card The card.
  /// @param drive The physical drive: `kDrive` by default, or `kSecondDrive`.
  /// @param name The device name `diskio.cpp` looks up for it: `kCardName` by
  /// default, or `kSecondCardName`.
  explicit Drive(FakeCard &card, BYTE drive = kDrive, const char *name = kCardName) : name_(name) {
    CDeviceNameService::Get()->AddDevice(name_, &card, TRUE);
    initialized = disk_initialize(drive) == 0;
  }

  ~Drive() { CDeviceNameService::Get()->RemoveDevice(name_, TRUE); }

  Drive(const Drive &) = delete;
  Drive &operator=(const Drive &) = delete;

  bool initialized = false;  ///< Whether `disk_initialize()` found the card.

 private:
  const char *name_;  ///< The device name the card is registered under.
};

/// @brief Reads sectors through `disk_read()`.
/// @param card The card, whose bytes the sectors read must hold.
/// @param sector The first sector.
/// @param count How many.
/// @param misalign Bytes the buffer starts after an aligned one: `0`, or
/// `kMisalign` for `diskio.cpp`'s path for buffers that are not word aligned.
/// @param drive The physical drive: `kDrive` by default.
/// @return Whether `disk_read()` succeeded and each sector holds the card's
/// byte for it.
bool ReadMatches(const FakeCard &card, LBA_t sector, UINT count, std::size_t misalign = 0, BYTE drive = kDrive) {
  std::vector<BYTE> buffer((count * kSectorSize) + misalign, 0);
  BYTE *out = buffer.data() + misalign;
  if (disk_read(drive, out, sector, count) != RES_OK) {
    return false;
  }
  bool right = true;
  for (UINT index = 0; index < count; ++index) {
    const BYTE expected = card.Byte(sector + index);
    const BYTE *first = out + (index * kSectorSize);
    right = right && std::all_of(first, first + kSectorSize, [expected](BYTE value) { return value == expected; });
  }
  return right;
}

/// @brief Reads a run of reads of `count` sectors each, each a sector on from
/// the one before.
/// @param card The card.
/// @param first The first read's first sector.
/// @param reads How many reads.
/// @param count The sectors of each.
/// @param misalign As for `ReadMatches()`.
/// @param drive As for `ReadMatches()`.
/// @return Whether each read held the card's bytes.
bool ReadRun(const FakeCard &card, LBA_t first, unsigned reads, UINT count, std::size_t misalign = 0,
             BYTE drive = kDrive) {
  bool right = true;
  for (unsigned index = 0; index < reads; ++index) {
    right = ReadMatches(card, first + index, count, misalign, drive) && right;
  }
  return right;
}

/// @brief Writes sectors through `disk_write()`, each filled with one byte.
/// @param sector The first sector.
/// @param count How many.
/// @param value Their byte.
/// @param misalign As for `ReadMatches()`.
/// @param drive As for `ReadMatches()`.
/// @return What `disk_write()` returns.
DRESULT WriteSectors(LBA_t sector, UINT count, BYTE value, std::size_t misalign = 0, BYTE drive = kDrive) {
  std::vector<BYTE> buffer((count * kSectorSize) + misalign, value);
  return disk_write(drive, buffer.data() + misalign, sector, count);
}

/// @brief A run of single-sector reads costs one command, and then one for
/// each read-ahead, which grow to the buffer's size.
void SingleSectorRun() {
  FakeCard card;
  Drive drive(card);
  const bool right = ReadRun(card, kRunStart, kRun, 1);
  Check(drive.initialized && right, kName, "a run of single-sector reads gets the card's sectors");
  Check(card.reads == (kReadAhead ? 1 + ReadAheadsFor(kRun - 1, 0) : kRun), kName,
        kReadAhead ? "and costs one command, then one for each read-ahead" : "and costs one command for each read");
  Check(card.largest == (kReadAhead ? kBufferSectors : 1), kName,
        kReadAhead ? "and its read-aheads grow to the buffer's size" : "and reads nothing ahead");
}

/// @brief A run of two-sector reads, each a sector on from the one before,
/// so each starts within the one before. Such reads are read ahead while two
/// sectors are less than `kDirectSectors`, which holds for sectors of 512
/// bytes; two sectors of 4096 bytes go to the card directly.
void OverlappingRun() {
  FakeCard card;
  Drive drive(card);
  constexpr UINT kPairSectors = 2;
  constexpr bool kPairsReadAhead = kReadAhead && kPairSectors < kDirectSectors;
  const bool right = ReadRun(card, kRunStart, kRun, kPairSectors);
  Check(right, kName, "a run of two-sector reads a sector apart gets the card's sectors");
  Check(card.reads == (kPairsReadAhead ? 1 + ReadAheadsFor(kRun, 1) : kRun), kName,
        kPairsReadAhead ? "and costs one command, then one for each read-ahead" : "and costs one command for each read");
}

/// @brief Reads here and there cost one command each and read nothing ahead.
void ScatteredReads() {
  FakeCard card;
  Drive drive(card);
  constexpr LBA_t kSectors[] = {10, 500, 3, 700, 11};
  bool right = true;
  for (LBA_t sector : kSectors) {
    right = ReadMatches(card, sector, 1) && right;
  }
  Check(right && card.reads == std::size(kSectors) && card.largest == 1, kName,
        "reads here and there cost one command each and read nothing ahead");
}

/// @brief A run of two single-sector reads costs one single-sector read and
/// one read-ahead, more sectors than two single reads.
void ShortRun() {
  FakeCard card;
  Drive drive(card);
  const bool right = ReadRun(card, kElsewhere, 2, 1);
  Check(right && card.reads == 2 && card.sectors_read == (kReadAhead ? 1 + kFirstSectors : 2), kName,
        kReadAhead ? "a run of two single-sector reads reads the first read-ahead"
                   : "a run of two single-sector reads reads two sectors");
}

/// @brief Writes of several sectors that partly overlap the buffer, one
/// ending at its first sector, one inside it and one from its last sector
/// on from a misaligned buffer, are served as written.
void PartlyOverlappingWrites() {
  FakeCard card;
  Drive drive(card);
  bool right = ReadRun(card, kRunStart, 2, 1);
  const LBA_t buffered = kRunStart + 1;
  const LBA_t buffer_end = buffered + kFirstSectors;
  constexpr UINT kWrite = 3;
  right = WriteSectors(buffered - (kWrite - 1), kWrite, 0xA1) == RES_OK && right;
  if constexpr (kFirstSectors > 2) {
    right = WriteSectors(buffered + 1, kFirstSectors - 2, 0xB2) == RES_OK && right;
  }
  right = WriteSectors(buffer_end - 1, kWrite, 0xC3, kMisalign) == RES_OK && right;
  const unsigned before = card.reads;
  right = ReadRun(card, buffered, kFirstSectors, 1) && right;
  Check(right && card.Byte(buffered) == 0xA1 && card.Byte(buffer_end - 1) == 0xC3, kName,
        "sectors written over part of the buffer are read as written");
  Check(card.reads - before == (kReadAhead ? 0 : kFirstSectors), kName,
        kReadAhead ? "from the buffer" : "from the card");
}

/// @brief After a failed write, which can leave some of its sectors on the
/// card, the card is read again.
void FailedWriteForgets() {
  FakeCard card;
  Drive drive(card);
  bool right = ReadRun(card, kRunStart, 2, 1);
  card.write_fails = true;
  const LBA_t written = kRunStart + 3;
  right = WriteSectors(written, 2, 0xD4) == RES_ERROR && right;
  const unsigned before = card.reads;
  right = ReadMatches(card, written, 1) && right;
  Check(right && card.Byte(written) == 0xD4 && card.reads == before + 1, kName,
        "after a failed write the card is read again");
}

/// @brief After `disk_initialize()` the card is read again, so a sector it
/// changed meanwhile is read as it is now.
void InitializeForgets() {
  FakeCard card;
  Drive drive(card);
  bool right = ReadRun(card, kRunStart, 2, 1);
  const LBA_t changed = kRunStart + 5;
  card.Set(changed, 0xE5);
  right = disk_initialize(kDrive) == 0 && right;
  const unsigned before = card.reads;
  right = ReadMatches(card, changed, 1) && right;
  Check(right && card.reads == before + 1, kName, "after disk_initialize() the card is read again");
}

/// @brief After `CTRL_EJECT` the drive reads nothing until `disk_initialize()`,
/// and then the card as it is now.
void EjectForgets() {
  FakeCard card;
  Drive drive(card);
  bool right = ReadRun(card, kRunStart, 2, 1);
  right = disk_ioctl(kDrive, CTRL_EJECT, nullptr) == RES_OK && card.removed && right;
  BYTE sector[kSectorSize] = {};
  const LBA_t changed = kRunStart + 3;
  Check(right && disk_read(kDrive, sector, changed, 1) == RES_NOTRDY, kName, "after CTRL_EJECT the drive is not ready");
  card.Set(changed, 0xF6);
  right = disk_initialize(kDrive) == 0 && ReadMatches(card, changed, 1);
  Check(right, kName, "and after disk_initialize() it reads the card as it is now");
}

/// @brief The read-ahead stops at the card's end: its last command ends
/// there and reads fewer sectors than the read-ahead would.
void StopsAtTheEnd() {
  FakeCard card;
  Drive drive(card);
  constexpr unsigned kLast = 6;
  const bool right = ReadRun(card, static_cast<LBA_t>(kCardSectors - kLast), kLast, 1);
  const bool stops = card.last_first + card.last_count == kCardSectors && card.last_count > 1;
  Check(right && card.past_end == 0 && (kReadAhead ? stops : card.largest == 1), kName,
        kReadAhead ? "the read-ahead stops at the card's end" : "reads at the card's end read nothing ahead");
}

/// @brief A read that straddles the buffer's end and follows the read before
/// costs the next read-ahead, from its first sector.
void FollowingReadStraddlesTheEnd() {
  FakeCard card;
  Drive drive(card);
  const LBA_t buffer_end = kRunStart + 1 + kFirstSectors;
  bool right = ReadRun(card, kRunStart, kFirstSectors, 1);
  const unsigned before = card.reads;
  constexpr UINT kStraddle = 4;
  right = ReadMatches(card, buffer_end - 1, kStraddle) && right;
  const bool command = card.reads == before + 1 && card.last_first == buffer_end - 1;
  Check(right && command && card.last_count == (kReadAhead ? 2 * kFirstSectors : kStraddle), kName,
        kReadAhead ? "a following read over the buffer's end costs the next read-ahead"
                   : "a read over a run's end costs one command for its sectors");
}

/// @brief A read that straddles the buffer's end and does not follow the
/// read before goes to the card as it is.
void OtherReadStraddlesTheEnd() {
  FakeCard card;
  Drive drive(card);
  const LBA_t buffer_end = kRunStart + 1 + kFirstSectors;
  bool right = ReadRun(card, kRunStart, 2, 1);
  constexpr UINT kStraddle = 4;
  right = ReadMatches(card, buffer_end - 2, kStraddle) && right;
  Check(right && card.reads == 3 && card.last_first == buffer_end - 2 && card.last_count == kStraddle, kName,
        "a read over the buffer's end that does not follow goes to the card as it is");
}

/// @brief A bad sector ahead of a run, the last one of its first read-ahead,
/// fails that read-ahead for the whole run, each read of the run goes to the
/// card, and a run elsewhere reads ahead again.
void BadSectorAhead() {
  FakeCard card;
  Drive drive(card);
  constexpr unsigned kReads = kFirstSectors;
  card.bad_sector = kRunStart + kReads;
  const bool right = ReadRun(card, kRunStart, kReads, 1);
  Check(right && card.failed_reads == (kReadAhead ? 1 : 0) && card.reads == kReads + (kReadAhead ? 1 : 0), kName,
        kReadAhead ? "a bad sector ahead of a run fails one read-ahead, and the run's reads go to the card"
                   : "a bad sector ahead of a run fails nothing");
  BYTE sector[kSectorSize] = {};
  Check(disk_read(kDrive, sector, kRunStart + kReads, 1) == RES_ERROR, kName, "reading the bad sector fails");
  const bool again = ReadRun(card, kElsewhere, 2, 1);
  Check(again && card.last_count == (kReadAhead ? kFirstSectors : 1), kName,
        kReadAhead ? "a run elsewhere reads ahead again" : "a run elsewhere reads nothing ahead");
}

/// @brief A bad sector in the requested range costs two failed reads with the
/// option, the read-ahead's and the request's own, and one without.
void BadSectorRequested() {
  FakeCard card;
  Drive drive(card);
  card.bad_sector = kRunStart + 1;
  bool right = ReadMatches(card, kRunStart, 1);
  BYTE sector[kSectorSize] = {};
  right = disk_read(kDrive, sector, kRunStart + 1, 1) == RES_ERROR && right;
  Check(right && card.failed_reads == (kReadAhead ? 2 : 1), kName,
        kReadAhead ? "a bad sector in a following read costs two failed reads"
                   : "a bad sector in a following read costs one failed read");
}

/// @brief A following read of `kDirectSectors` goes to the card as it is, and
/// one a sector smaller is read ahead.
void DirectReads() {
  FakeCard card;
  Drive drive(card);
  bool right = ReadMatches(card, kRunStart, 1);
  right = ReadMatches(card, kRunStart + 1, kDirectSectors) && right;
  Check(right && card.reads == 2 && card.last_first == kRunStart + 1 && card.last_count == kDirectSectors, kName,
        "a following read of the direct size goes to the card as it is");
  right = ReadMatches(card, kElsewhere, 1);
  right = ReadMatches(card, kElsewhere + 1, kDirectSectors - 1) && right;
  Check(right && card.last_count == (kReadAhead ? std::max(kFirstSectors, kDirectSectors - 1) : kDirectSectors - 1),
        kName,
        kReadAhead ? "a following read a sector smaller is read ahead" : "a following read a sector smaller too");
}

/// @brief A read the buffer holds comes from the buffer, whatever its size,
/// and a read larger than the buffer goes to the card as it is.
void HeldAndLargeReads() {
  FakeCard card;
  Drive drive(card);
  bool right = ReadRun(card, kRunStart, 2, 1);
  const unsigned before = card.reads;
  right = ReadMatches(card, kRunStart + 1, kFirstSectors) && right;
  Check(right && card.reads == before + (kReadAhead ? 0 : 1), kName,
        kReadAhead ? "a read of all the buffer holds comes from the buffer"
                   : "a read of a run's sectors goes to the card");
  right = ReadMatches(card, kElsewhere, 1);
  right = ReadMatches(card, kElsewhere + 1, kBufferSectors + 1) && right;
  Check(right && card.last_first == kElsewhere + 1 && card.last_count == kBufferSectors + 1, kName,
        "a following read larger than the buffer goes to the card as it is");
}

/// @brief Reads into buffers that are not word aligned get the card's
/// sectors.
void MisalignedReads() {
  FakeCard card;
  Drive drive(card);
  constexpr unsigned kReads = 40;
  Check(ReadRun(card, kRunStart, kReads, 1, kMisalign), kName,
        "a run of reads into misaligned buffers gets the card's sectors");
}

/// @brief A drive whose buffer the heap cannot give reads every sector from
/// the card, gets the card's sectors and logs one warning that names the
/// drive's device. A failed write does not make it try again. After
/// `disk_initialize()` with a heap that gives the buffer, a run reads ahead
/// again.
void NoBufferReadsFromTheCard() {
  FakeCard card;
  s_heap_fails = true;
  Drive drive(card, kSecondDrive, kSecondCardName);
  const unsigned before = CLogger::Get()->Written();
  constexpr unsigned kReads = 3 * kFirstSectors;
  bool right = ReadRun(card, kRunStart, kReads, 1, 0, kSecondDrive);
  Check(drive.initialized && right && card.reads == kReads && card.largest == 1, kName,
        "a drive whose buffer the heap cannot give reads each sector from the card");
  const bool warned = CLogger::Get()->Written() == before + 1 &&
                      CLogger::Get()->Last().find(kSecondCardName) != std::string::npos;
  Check(kReadAhead ? warned : CLogger::Get()->Written() == before, kName,
        kReadAhead ? "and logs one warning that names the drive's device" : "and logs nothing");
  card.write_fails = true;
  right = WriteSectors(kElsewhere, 1, 0xA7, 0, kSecondDrive) == RES_ERROR;
  card.write_fails = false;
  right = ReadRun(card, kRunStart, kReads, 1, 0, kSecondDrive) && right;
  Check(right && card.reads == 2 * kReads && card.largest == 1 && CLogger::Get()->Written() == before + (kReadAhead ? 1 : 0),
        kName, "after a failed write it still reads each sector from the card, and logs nothing more");
  s_heap_fails = false;
  right = disk_initialize(kSecondDrive) == 0 && ReadRun(card, kElsewhere, 2, 1, 0, kSecondDrive);
  Check(right && card.last_count == (kReadAhead ? kFirstSectors : 1), kName,
        kReadAhead ? "after disk_initialize() a run reads ahead again" : "after disk_initialize() a run reads nothing ahead");
}

/// @brief FatFs's physical drive that `diskio.cpp` maps to `kUsbName`: `2`.
constexpr BYTE kUsbDrive = 2;

/// @brief The device name `diskio.cpp` looks up for drive 2: `"umsd1"`.
constexpr const char *kUsbName = "umsd1";

/// @brief The most sectors one write command gives a card: 16 MByte,
/// `MAX_WRITE_SECTORS_CARD` in `diskio.cpp`.
constexpr unsigned kCardWriteSectors = static_cast<unsigned>(0x1000000 / kSectorSize);

/// @brief The most sectors one write command gives any other device: 64 KByte,
/// `MAX_WRITE_SECTORS_OTHER` in `diskio.cpp`.
constexpr unsigned kOtherWriteSectors = static_cast<unsigned>(0x10000 / kSectorSize);

/// @brief Whether each of a run of sectors holds one byte.
/// @param card The card.
/// @param first The run's first sector.
/// @param count Its sectors.
/// @param value The byte.
/// @return True if each does.
bool Holds(const FakeCard &card, std::uint64_t first, std::uint64_t count, BYTE value) {
  for (std::uint64_t sector = first; sector < first + count; ++sector) {
    if (card.Byte(sector) != value) {
      return false;
    }
  }
  return true;
}

/// @brief A write goes to a card in commands of up to `kCardWriteSectors`,
/// and to a USB drive in commands of up to `kOtherWriteSectors`, from aligned
/// and misaligned buffers alike, and each sector lands where it should.
void WritesSplitByDevice() {
  constexpr UINT kCardWrite = kCardWriteSectors + 3;
  FakeCard card(kCardWrite + kRunStart);
  {
    Drive drive(card);
    const bool right = WriteSectors(kRunStart, kCardWrite, 0x5A) == RES_OK && Holds(card, kRunStart, kCardWrite, 0x5A);
    Check(drive.initialized && right && card.writes == 2 && card.largest_write == kCardWriteSectors, kName,
          "a write of more than 16 MByte goes to a card as a command of 16 MByte and one of the rest");
  }
  constexpr UINT kUsbWrite = (2 * kOtherWriteSectors) + 5;
  FakeCard usb;
  Drive drive(usb, kUsbDrive, kUsbName);
  bool right = WriteSectors(kRunStart, kUsbWrite, 0x6B, kMisalign, kUsbDrive) == RES_OK &&
               Holds(usb, kRunStart, kUsbWrite, 0x6B) && usb.Byte(kRunStart + kUsbWrite) == FakeCard::Mark(kRunStart + kUsbWrite);
  Check(drive.initialized && right && usb.writes == 3 && usb.largest_write == kOtherWriteSectors, kName,
        "a write to a USB drive goes as commands of 64 KByte at most, from a misaligned buffer too");
}

}  // namespace

int main() {
  CDeviceNameService names;
  NoBufferReadsFromTheCard();
  SingleSectorRun();
  OverlappingRun();
  ScatteredReads();
  ShortRun();
  PartlyOverlappingWrites();
  FailedWriteForgets();
  InitializeForgets();
  EjectForgets();
  StopsAtTheEnd();
  FollowingReadStraddlesTheEnd();
  OtherReadStraddlesTheEnd();
  BadSectorAhead();
  BadSectorRequested();
  DirectReads();
  HeldAndLargeReads();
  MisalignedReads();
  WritesSplitByDevice();
  return prvsly::test::Finish();
}
