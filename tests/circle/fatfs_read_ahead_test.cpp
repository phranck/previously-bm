//
// fatfs_read_ahead_test.cpp
//
// Tests of the read-ahead for FatFs's reads (addon/fatfs/readahead.h in the
// pinned Circle integration): a run of reads, each
// starting within or right after the one before, costs the card one command
// for each read-ahead, which starts at CReadAhead::FirstSectors and doubles
// up to CReadAhead::Sectors while the run goes on. That holds for the
// single-sector reads FatFs makes following a cluster chain, and for the
// two-sector reads newlib makes for each 512-byte block the NeXT reads.
// Reads here and there cost one each and read nothing ahead; the sectors
// served are the card's, also after a write; and the read-ahead stops at the
// device's end, after a failed read, for a read larger than its buffer, and
// once it was told to forget.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <readahead.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/testing/check.hpp"

namespace {

using prvsly::test::Check;

constexpr const char *kName = "FatFs read-ahead";

/// @brief Bytes in a sector.
constexpr std::size_t kSectorSize = CReadAhead::SectorSize;

/// @brief The card's sectors.
constexpr std::uint64_t kCardSectors = 1000;

/// @brief Where the run of reads starts.
constexpr std::uint64_t kRunStart = 100;

/// @brief A run of reads longer than three of the largest read-aheads.
constexpr unsigned kRun = (3 * CReadAhead::Sectors) + 10;

/// @brief The sectors of one of newlib's reads for a 512-byte block: `2`,
/// its buffer of 1024 bytes.
constexpr unsigned kPairSectors = 2;

/// @brief How many of the read-aheads a run needs to cover a number of
/// sectors after its first read, as the read-ahead grows: the first reads
/// `FirstSectors`, each after it twice the one before, up to `Sectors`.
/// @param sectors The sectors after the first read.
/// @param overlap The sectors each read-ahead after the first reads again,
/// which the run's read that started it held already: `0` for single-sector
/// reads, `1` for reads of two sectors that start a sector apart.
/// @return The read-aheads.
unsigned ReadAheadsFor(unsigned sectors, unsigned overlap) {
  unsigned read_aheads = 0;
  unsigned covered = 0;
  unsigned window = CReadAhead::FirstSectors;
  while (covered < sectors) {
    covered += read_aheads == 0 ? window : window - overlap;
    ++read_aheads;
    window = std::min(window * 2, CReadAhead::Sectors);
  }
  return read_aheads;
}

/// @brief A card in memory, each sector filled with a byte of its own,
/// which counts the commands it is given.
class Card {
 public:
  Card() : data_(kCardSectors * kSectorSize) {
    for (std::uint64_t sector = 0; sector < kCardSectors; ++sector) {
      Set(sector, Mark(sector));
    }
  }

  /// @brief The byte a sector is filled with at first.
  /// @param sector The sector.
  /// @return Its byte.
  static std::uint8_t Mark(std::uint64_t sector) { return static_cast<std::uint8_t>((sector * 7) + 1); }

  /// @brief Fills a sector with a byte, as a write to the card does.
  /// @param sector The sector.
  /// @param value The byte.
  void Set(std::uint64_t sector, std::uint8_t value) {
    std::fill_n(data_.begin() + static_cast<std::ptrdiff_t>(sector * kSectorSize), kSectorSize, value);
  }

  /// @brief Reads sectors as one command.
  /// @param out Where they go.
  /// @param sector The first.
  /// @param count How many, the card's end permitting.
  /// @return The sectors read.
  unsigned Read(u8 *out, std::uint64_t sector, unsigned count) {
    ++commands;
    const auto available = static_cast<unsigned>(std::min<std::uint64_t>(count, kCardSectors - sector));
    std::copy_n(data_.begin() + static_cast<std::ptrdiff_t>(sector * kSectorSize), available * kSectorSize, out);
    largest = std::max(largest, available);
    return available;
  }

  /// @brief CReadAhead's read function, as diskio.cpp's read_ahead().
  /// @param context The card.
  /// @param buffer Where the sectors go.
  /// @param sector The first.
  /// @param max_count How many.
  /// @return The sectors read, 0 while the card fails.
  static unsigned ReadAhead(void *context, u8 *buffer, u64 sector, unsigned max_count) {
    auto *card = static_cast<Card *>(context);
    ++card->read_aheads;
    if (card->failing || sector >= kCardSectors) {
      return 0;
    }
    return card->Read(buffer, sector, max_count);
  }

  /// @brief Reads sectors as diskio.cpp's disk_read() does: through the
  /// read-ahead, or from the card.
  /// @param ahead The read-ahead.
  /// @param sector The first sector.
  /// @param count How many.
  /// @return Whether each sector read holds the card's byte for it.
  bool ReadSectors(CReadAhead &ahead, std::uint64_t sector, unsigned count) {
    std::vector<u8> out(count * kSectorSize, 0);
    if (ahead.Read(out.data(), sector, count, &Card::ReadAhead, this) == FALSE) {
      (void)Read(out.data(), sector, count);
    }
    bool right = true;
    for (unsigned index = 0; index < count; ++index) {
      const auto first = out.begin() + static_cast<std::ptrdiff_t>(index * kSectorSize);
      const std::uint8_t expected = MarkNow(sector + index);
      right = right && std::all_of(first, first + kSectorSize, [expected](u8 value) { return value == expected; });
    }
    return right;
  }

  /// @brief Reads one sector, as ReadSectors() does.
  /// @param ahead The read-ahead.
  /// @param sector The sector.
  /// @return The sector's byte, or 0 if the sector read differs within or
  ///         from the card's.
  std::uint8_t ReadSector(CReadAhead &ahead, std::uint64_t sector) {
    return ReadSectors(ahead, sector, 1) ? MarkNow(sector) : 0;
  }

  /// @brief Reads a run of reads of COUNT sectors each, each a sector on
  /// from the one before.
  /// @param ahead The read-ahead.
  /// @param first The first read's first sector.
  /// @param reads How many reads.
  /// @param count The sectors of each.
  /// @return Whether each held the card's bytes.
  bool ReadRun(CReadAhead &ahead, std::uint64_t first, unsigned reads, unsigned count) {
    bool right = true;
    for (unsigned index = 0; index < reads; ++index) {
      right = ReadSectors(ahead, first + index, count) && right;
    }
    return right;
  }

  unsigned commands = 0;     ///< The commands the card was given.
  unsigned largest = 0;      ///< The most sectors one command read.
  unsigned read_aheads = 0;  ///< The read-aheads tried, failed ones included.
  bool failing = false;      ///< Whether a read-ahead fails.

 private:
  /// @brief The byte a sector holds now.
  /// @param sector The sector.
  /// @return Its byte.
  std::uint8_t MarkNow(std::uint64_t sector) const { return data_[sector * kSectorSize]; }

  std::vector<u8> data_;  ///< The sectors.
};

/// @brief A run of single-sector reads costs one command, and then one for
/// each read-ahead, which grow to the largest.
void SingleRunCostsOneCommandPerReadAhead() {
  Card card;
  CReadAhead ahead;
  const bool right = card.ReadRun(ahead, kRunStart, kRun, 1);
  Check(right, kName, "a run of single-sector reads gets the card's sectors");
  Check(card.commands == 1 + ReadAheadsFor(kRun - 1, 0), kName,
        "and costs one command for each read-ahead after the first read");
  Check(card.largest == CReadAhead::Sectors, kName, "and its read-aheads grow to the largest");
}

/// @brief A run of two-sector reads, each a sector on from the one before, as
/// newlib reads the NeXT's 512-byte blocks one after the other, costs one
/// command, and then one for each read-ahead.
void PairRunCostsOneCommandPerReadAhead() {
  Card card;
  CReadAhead ahead;
  const bool right = card.ReadRun(ahead, kRunStart, kRun, kPairSectors);
  Check(right, kName, "a run of two-sector reads a sector apart gets the card's sectors");
  Check(card.commands == 1 + ReadAheadsFor(kRun, 1), kName,
        "and costs one command for each read-ahead after the first read");
}

/// @brief A short run reads only the first read-ahead's sectors ahead.
void ShortRunReadsTheFirstReadAhead() {
  Card card;
  CReadAhead ahead;
  constexpr unsigned kShortRun = 6;
  const bool right = card.ReadRun(ahead, kRunStart, kShortRun, kPairSectors);
  Check(right && card.commands == 2 && card.largest == CReadAhead::FirstSectors, kName,
        "a short run costs two commands and reads the first read-ahead's sectors ahead");
}

/// @brief Reads here and there cost one command each and read nothing ahead.
void ScatteredReadsCostOneEach() {
  Card card;
  CReadAhead ahead;
  constexpr std::uint64_t kSectors[] = {10, 500, 3, 700, 11};
  bool right = true;
  for (std::uint64_t sector : kSectors) {
    right = right && card.ReadSector(ahead, sector) == Card::Mark(sector);
  }
  Check(right && card.commands == std::size(kSectors) && card.largest == 1, kName,
        "reads here and there cost one command each and read nothing ahead");
}

/// @brief A sector written after it was read ahead is served as written.
void WrittenSectorsAreServed() {
  Card card;
  CReadAhead ahead;
  (void)card.ReadRun(ahead, kRunStart, 2, 1);
  constexpr std::uint64_t kWritten = kRunStart + 5;
  constexpr std::uint8_t kNew = 0xEE;
  card.Set(kWritten, kNew);
  const std::vector<u8> written(kSectorSize, kNew);
  ahead.Written(written.data(), kWritten, 1);
  const unsigned before = card.commands;
  Check(card.ReadSector(ahead, kWritten) == kNew && card.commands == before, kName,
        "a sector written after it was read ahead is served as written");
}

/// @brief The read-ahead stops at the card's end.
void StopsAtTheEnd() {
  Card card;
  CReadAhead ahead;
  constexpr unsigned kLast = 6;
  Check(card.ReadRun(ahead, kCardSectors - kLast, kLast, 1) && card.largest == kLast - 1, kName,
        "the read-ahead stops at the card's end");
}

/// @brief A failed read-ahead leaves the reads to the card.
void FailedReadAheadFallsBack() {
  Card card;
  CReadAhead ahead;
  card.failing = true;
  constexpr unsigned kCount = 5;
  Check(card.ReadRun(ahead, kRunStart, kCount, 1) && card.commands == kCount, kName,
        "a failed read-ahead leaves each read to the card");
}

/// @brief After a failed read-ahead the run reads nothing ahead, so a bad
/// sector nobody asked for is not tried again on every read; a run that starts
/// elsewhere tries again.
void FailedReadAheadIsNotRetriedInTheRun() {
  Card card;
  CReadAhead ahead;
  card.failing = true;
  constexpr unsigned kCount = 5;
  bool right = card.ReadRun(ahead, kRunStart, kCount, 1);
  Check(right && card.read_aheads == 1, kName, "a failed read-ahead is tried once for the rest of its run");
  constexpr std::uint64_t kElsewhere = 600;
  right = card.ReadRun(ahead, kElsewhere, 2, 1) && right;
  Check(right && card.read_aheads == 2, kName, "a run that starts elsewhere tries again");
}

/// @brief A read of DirectSectors or more that the buffer does not hold goes
/// to the card whole, also where it follows the read before, so a large read
/// is not copied through the buffer.
void DirectReadGoesToTheCard() {
  Card card;
  CReadAhead ahead;
  bool right = card.ReadSectors(ahead, kRunStart, 1);
  right = card.ReadSectors(ahead, kRunStart + 1, CReadAhead::DirectSectors) && right;
  Check(right && card.read_aheads == 0 && card.largest == CReadAhead::DirectSectors, kName,
        "a following read of DirectSectors the buffer does not hold goes to the card whole");
}

/// @brief A read the buffer holds comes from the buffer, whatever its size.
void HeldReadComesFromTheBuffer() {
  Card card;
  CReadAhead ahead;
  bool right = card.ReadRun(ahead, kRunStart, 2, 1);
  const unsigned before = card.commands;
  right = card.ReadSectors(ahead, kRunStart + 1, CReadAhead::DirectSectors) && right;
  Check(right && card.commands == before, kName, "a read of DirectSectors the buffer holds comes from the buffer");
}

/// @brief A read elsewhere ends a run.
void ReadElsewhereEndsTheRun() {
  Card card;
  CReadAhead ahead;
  constexpr std::uint64_t kElsewhere = 600;
  bool right = card.ReadSectors(ahead, kRunStart, kPairSectors);
  right = card.ReadSectors(ahead, kElsewhere, kPairSectors) && right;
  right = card.ReadSectors(ahead, kRunStart + 1, kPairSectors) && right;
  Check(right && card.commands == 3 && card.largest == kPairSectors, kName,
        "a read elsewhere between two that follow each other reads nothing ahead");
}

/// @brief A read larger than the read-ahead's buffer goes to the card whole.
void LargeReadGoesToTheCard() {
  Card card;
  CReadAhead ahead;
  bool right = card.ReadSectors(ahead, kRunStart, kPairSectors);
  right = card.ReadSectors(ahead, kRunStart + 1, CReadAhead::Sectors + 1) && right;
  Check(right && card.commands == 2 && card.largest == CReadAhead::Sectors + 1, kName,
        "a read larger than the buffer goes to the card whole, also where it follows the read before");
}

/// @brief After Invalidate() the card is read again.
void InvalidateForgets() {
  Card card;
  CReadAhead ahead;
  (void)card.ReadRun(ahead, kRunStart, 2, 1);
  constexpr std::uint8_t kChanged = 0x5A;
  card.Set(kRunStart + 3, kChanged);
  ahead.Invalidate();
  Check(card.ReadSector(ahead, kRunStart + 3) == kChanged, kName, "once told to forget, it reads the card again");
}

}  // namespace

int main() {
  SingleRunCostsOneCommandPerReadAhead();
  PairRunCostsOneCommandPerReadAhead();
  ShortRunReadsTheFirstReadAhead();
  ScatteredReadsCostOneEach();
  WrittenSectorsAreServed();
  StopsAtTheEnd();
  FailedReadAheadFallsBack();
  FailedReadAheadIsNotRetriedInTheRun();
  DirectReadGoesToTheCard();
  HeldReadComesFromTheBuffer();
  ReadElsewhereEndsTheRun();
  LargeReadGoesToTheCard();
  InvalidateForgets();
  return prvsly::test::Finish();
}
