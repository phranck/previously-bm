//
// card_partition_test.cpp
//
// Tests the card's partition growing to the card (core/storage/card_partition.hpp), on cards in memory laid out as
// the release's card image (core/storage/memory_card.hpp): the partition, the boot sector, its backup and the FSInfo
// sector reach the card's end; the FAT's reach and the MBR's bound the growth; a card of another layout, a FAT sized
// for its volume and a card already grown stay as they are; FAT entries past the old end are zeroed and those before
// it kept; and a grow stopped after any of its writes leaves the file system within its partition and the clusters
// untouched, and the next grow ends where an uninterrupted one does. tests/circle/fatfs_card_partition_test.cpp mounts
// such cards with FatFs.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/storage/card_partition.hpp"
#include "core/storage/little_endian.hpp"
#include "core/storage/memory_card.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstdint>
#include <optional>

namespace {

using prvsly::CardGrowth;
using prvsly::GetLittleEndian;
using prvsly::GrowCardPartition;
using prvsly::kCardSectorBytes;
using prvsly::test::Check;
using prvsly::test::MemoryCard;
using prvsly::test::MemoryCardLayout;

/// The test's name in its output.
constexpr const char *kName = "card partition";
/// The partition's first sector, as in the image.
constexpr std::uint64_t kFirst = 8192;
/// The image's file system: `65536` sectors after the partition's start.
constexpr std::uint32_t kImageSectors = 65536;
/// Each FAT's sectors: `1024`, entries for `131070` clusters of one sector.
constexpr std::uint32_t kFatSectors = 1024;
/// The reserved sectors before the first FAT.
constexpr std::uint16_t kReserved = 32;
/// Where the clusters start in the partition: after the reserved sectors and both FATs.
constexpr std::uint64_t kDataStart = kReserved + 2 * std::uint64_t{kFatSectors};
/// The bytes of a FAT32 entry: `4`.
constexpr std::uint64_t kEntryBytes = 4;
/// How far the FAT reaches: its entries less the first two, each a sector, after the data's start.
constexpr std::uint64_t kFatReach = kDataStart + kFatSectors * kCardSectorBytes / kEntryBytes - 2;
/// A card longer than the image, shorter than the FAT reaches: the partition's start, the image and `20000` sectors.
constexpr std::uint64_t kLargerCard = kFirst + kImageSectors + 20000;
/// The sectors of the MBR's 32-bit sector numbers: `2^32`.
constexpr std::uint64_t kMbrReach = std::uint64_t{1} << 32U;
/// A byte that is not zero, written into the FAT's tail.
constexpr std::uint8_t kStale = 0x5A;
/// The MBR's first partition entry's type: byte `450`.
constexpr std::size_t kFirstEntryType = 450;
/// The MBR's second partition entry's type: byte `466`.
constexpr std::size_t kSecondEntryType = 466;
/// A Linux partition's type: `0x83`.
constexpr std::uint8_t kLinuxType = 0x83;
/// An NTFS or exFAT partition's type: `0x07`.
constexpr std::uint8_t kExfatType = 0x07;

/** @brief The image's layout, to the tests' scale. @return It. */
MemoryCardLayout ImageLayout() {
  return {.partition_first = kFirst, .partition_sectors = kImageSectors, .reserved = kReserved, .fat_sectors = kFatSectors};
}

/**
 * @brief A card formatted as the image.
 * @param sectors The card's length.
 * @param layout The layout.
 * @return The card.
 */
MemoryCard Formatted(std::uint64_t sectors, const MemoryCardLayout &layout = ImageLayout()) {
  MemoryCard card(sectors);
  prvsly::test::FormatMemoryCard(card, layout);
  return card;
}

/** @brief The MBR's partition length. @param card The card. @return Its sectors. */
std::uint32_t PartitionSectors(const MemoryCard &card) {
  return GetLittleEndian<std::uint32_t>(card.At(0), prvsly::test::kMbrPartitionSectors);
}

/** @brief The boot sector's file system length. @param card The card. @return Its sectors. */
std::uint32_t FileSystemSectors(const MemoryCard &card) {
  return GetLittleEndian<std::uint32_t>(card.At(kFirst), prvsly::test::kBootTotalSectors);
}

/** @brief The backup boot sector's file system length. @param card The card. @return Its sectors. */
std::uint32_t BackupSectors(const MemoryCard &card) {
  return GetLittleEndian<std::uint32_t>(card.At(kFirst + prvsly::test::kBackupSector), prvsly::test::kBootTotalSectors);
}

/** @brief The FSInfo sector's free clusters. @param card The card. @return The count. */
std::uint32_t FreeClusters(const MemoryCard &card) {
  return GetLittleEndian<std::uint32_t>(card.At(kFirst + prvsly::test::kInfoSector), prvsly::test::kInfoFreeCount);
}

/** @brief Checks a grow on a card longer than the image, which reaches its end. */
void TestGrowsToTheCard() {
  MemoryCard card = Formatted(kLargerCard);
  const std::uint32_t free_before = FreeClusters(card);
  const prvsly::CardGrowthReport report = GrowCardPartition(card);
  const std::uint64_t sectors = kLargerCard - kFirst;
  Check(report.growth == CardGrowth::Grown && report.sectors_before == kImageSectors && report.sectors_after == sectors,
        kName, "a card longer than the image grows, and says from what to what");
  Check(PartitionSectors(card) == sectors && FileSystemSectors(card) == sectors && BackupSectors(card) == sectors, kName,
        "the partition, the boot sector and its backup reach the card's end");
  Check(FreeClusters(card) == free_before + (sectors - kImageSectors), kName,
        "FSInfo counts the new clusters as free besides the old free ones");
  const unsigned writes = card.Writes();
  Check(GrowCardPartition(card).growth == CardGrowth::Whole && card.Writes() == writes, kName,
        "a second grow finds it whole and writes nothing");
}

/** @brief Checks that the FAT's reach and the MBR's bound the growth. */
void TestBounds() {
  MemoryCard far = Formatted(kFirst + kFatReach + 5000);
  Check(GrowCardPartition(far).growth == CardGrowth::Grown && PartitionSectors(far) == kFatReach &&
            FileSystemSectors(far) == kFatReach,
        kName, "a card longer than the FAT reaches grows as far as the FAT reaches");

  // A FAT with entries for 2^25 clusters of 128 sectors, which reach past what an MBR holds.
  const MemoryCardLayout huge_layout{.partition_first = kFirst, .partition_sectors = 1048576, .cluster_sectors = 128,
                                     .reserved = kReserved, .fat_sectors = 262144};
  MemoryCard huge = Formatted(kMbrReach + 100000, huge_layout);
  Check(GrowCardPartition(huge).growth == CardGrowth::Grown &&
            kFirst + PartitionSectors(huge) == kMbrReach - 1 && FileSystemSectors(huge) == PartitionSectors(huge),
        kName, "a card past what an MBR holds grows to the MBR's last sector");

  MemoryCard smaller = Formatted(kFirst + kImageSectors - 1000);
  const unsigned writes = smaller.Writes();
  Check(GrowCardPartition(smaller).growth == CardGrowth::Whole && smaller.Writes() == writes &&
            PartitionSectors(smaller) == kImageSectors,
        kName, "a card shorter than its partition is left as it is");
}

/** @brief Checks the cards that are not grown. */
void TestNotGrowable() {
  MemoryCard two = Formatted(kLargerCard);
  std::array<std::uint8_t, kCardSectorBytes> mbr = two.At(0);
  mbr.at(kSecondEntryType) = kLinuxType;
  static_cast<void>(two.Write(0, mbr));
  Check(GrowCardPartition(two).growth == CardGrowth::NotGrowable && PartitionSectors(two) == kImageSectors, kName,
        "a card with a second partition is left as it is");

  MemoryCard other = Formatted(kLargerCard);
  mbr = other.At(0);
  mbr.at(kFirstEntryType) = kExfatType;
  static_cast<void>(other.Write(0, mbr));
  Check(GrowCardPartition(other).growth == CardGrowth::NotGrowable, kName, "a partition of another type is left");

  MemoryCard blank(kLargerCard);
  Check(GrowCardPartition(blank).growth == CardGrowth::NotGrowable && blank.Writes() == 0, kName,
        "a card without an MBR is left");

  MemoryCard longer = Formatted(kLargerCard);
  mbr = longer.At(0);
  prvsly::PutLittleEndian<std::uint32_t>(mbr, prvsly::test::kMbrPartitionSectors, kImageSectors - 1);
  static_cast<void>(longer.Write(0, mbr));
  Check(GrowCardPartition(longer).growth == CardGrowth::NotGrowable, kName,
        "a file system longer than its partition is left");

  // A FAT sized for the volume alone: its entries end with the image's clusters.
  const std::uint32_t tight_fat = 128;
  const std::uint64_t tight_sectors = kReserved + 2 * tight_fat + tight_fat * kCardSectorBytes / kEntryBytes - 2;
  MemoryCard tight = Formatted(kLargerCard, {.partition_first = kFirst, .partition_sectors = static_cast<std::uint32_t>(tight_sectors),
                                             .reserved = kReserved, .fat_sectors = tight_fat});
  const unsigned writes = tight.Writes();
  Check(GrowCardPartition(tight).growth == CardGrowth::Whole && tight.Writes() == writes, kName,
        "a FAT sized for its volume alone grows nothing");

  MemoryCard unreadable = Formatted(kLargerCard);
  unreadable.FailReads();
  Check(GrowCardPartition(unreadable).growth == CardGrowth::Failed && PartitionSectors(unreadable) == kImageSectors,
        kName, "a card that can't be read fails and keeps its partition");
}

/** @brief Checks that the FAT's entries past the old end are zeroed, and the ones before it kept. */
void TestFatTail() {
  MemoryCard card = Formatted(kLargerCard);
  const std::uint64_t old_clusters = kImageSectors - kDataStart;
  const std::uint64_t last_entry_byte = (old_clusters + 1) * kEntryBytes;  // The old last cluster's entry.
  for (std::uint64_t fat = 0; fat < 2; ++fat) {
    const std::uint64_t fat_first = kFirst + kReserved + fat * kFatSectors;
    std::array<std::uint8_t, kCardSectorBytes> sector = card.At(fat_first + last_entry_byte / kCardSectorBytes);
    sector.fill(kStale);
    static_cast<void>(card.Write(fat_first + last_entry_byte / kCardSectorBytes, sector));
    std::array<std::uint8_t, kCardSectorBytes> later{};
    later.fill(kStale);
    static_cast<void>(card.Write(fat_first + kFatSectors - 1, later));
  }
  Check(GrowCardPartition(card).growth == CardGrowth::Grown, kName, "a card with stale bytes in its FAT's tail grows");
  bool tail_zero = true;
  bool kept = true;
  const std::uint64_t new_end_byte = (kLargerCard - kFirst - kDataStart + 2) * kEntryBytes;
  for (std::uint64_t fat = 0; fat < 2; ++fat) {
    const std::uint64_t fat_first = kFirst + kReserved + fat * kFatSectors;
    const std::array<std::uint8_t, kCardSectorBytes> sector = card.At(fat_first + last_entry_byte / kCardSectorBytes);
    for (std::size_t byte = 0; byte < kCardSectorBytes; ++byte) {
      const std::uint64_t at = last_entry_byte / kCardSectorBytes * kCardSectorBytes + byte;
      if (at < last_entry_byte + kEntryBytes) {
        kept = kept && sector.at(byte) == kStale;
      } else if (at < new_end_byte) {
        tail_zero = tail_zero && sector.at(byte) == 0;
      }
    }
    kept = kept && card.At(fat_first + kFatSectors - 1).at(0) == kStale;
  }
  Check(tail_zero, kName, "the entries of the new clusters are zero, free, in both FATs");
  Check(kept, kName, "the old clusters' entries, and the entries past the new end, are kept");
}

/** @brief Checks a grow that meets a sector it can't read or write, and an FSInfo sector without its signatures. */
void TestUnreadableSectors() {
  MemoryCard no_boot = Formatted(kLargerCard);
  no_boot.FailReadsOf(kFirst);
  Check(GrowCardPartition(no_boot).growth == CardGrowth::Failed && PartitionSectors(no_boot) == kImageSectors, kName,
        "a boot sector that can't be read fails the grow and keeps the partition");

  const std::uint64_t tail_byte = (kImageSectors - kDataStart + 2) * kEntryBytes;  // The first new cluster's entry.
  MemoryCard no_tail = Formatted(kLargerCard);
  no_tail.FailReadsOf(kFirst + kReserved + tail_byte / kCardSectorBytes);
  Check(GrowCardPartition(no_tail).growth == CardGrowth::Failed && PartitionSectors(no_tail) == kImageSectors &&
            FileSystemSectors(no_tail) == kImageSectors,
        kName, "a FAT tail that can't be read fails the grow before it writes the MBR");

  MemoryCard stale = Formatted(kLargerCard);
  std::array<std::uint8_t, kCardSectorBytes> stale_sector{};
  stale_sector.fill(kStale);
  static_cast<void>(stale.Write(kFirst + kReserved + tail_byte / kCardSectorBytes + 1, stale_sector));
  stale.StopAfter(0);
  Check(GrowCardPartition(stale).growth == CardGrowth::Failed && PartitionSectors(stale) == kImageSectors, kName,
        "a FAT tail that can't be written fails the grow before it writes the MBR");

  MemoryCard no_info = Formatted(kLargerCard);
  no_info.FailReadsOf(kFirst + prvsly::test::kInfoSector);
  Check(GrowCardPartition(no_info).growth == CardGrowth::Failed && FileSystemSectors(no_info) == kImageSectors, kName,
        "an FSInfo sector that can't be read fails the grow before it lengthens the file system");

  MemoryCard unsigned_info = Formatted(kLargerCard);
  static_cast<void>(unsigned_info.Write(kFirst + prvsly::test::kInfoSector, std::array<std::uint8_t, kCardSectorBytes>{}));
  Check(GrowCardPartition(unsigned_info).growth == CardGrowth::Grown &&
            FileSystemSectors(unsigned_info) == kLargerCard - kFirst && FreeClusters(unsigned_info) == 0,
        kName, "an FSInfo sector without its signatures is left as it is, and the file system grows");

  // A partition that starts on the last sector an MBR reaches, which leaves it no room to grow into.
  MemoryCardLayout last_layout = ImageLayout();
  last_layout.partition_first = static_cast<std::uint32_t>(kMbrReach - 1);
  MemoryCard last = Formatted(kMbrReach + kImageSectors + 1000, last_layout);
  const unsigned writes = last.Writes();
  Check(GrowCardPartition(last).growth == CardGrowth::Whole && last.Writes() == writes, kName,
        "a partition at the end of what an MBR reaches is left as it is");
}

/**
 * @brief Whether a card stopped in a grow holds what a computer reads as the same files: the file system within its
 *        partition, the backup of the boot sector a length the partition holds, and every sector the grow does not
 *        write as before.
 * @param card The card after the stopped grow.
 * @param before The card before it.
 * @return Whether it does.
 */
bool Consistent(const MemoryCard &card, const MemoryCard &before) {
  if (FileSystemSectors(card) > PartitionSectors(card) || BackupSectors(card) > PartitionSectors(card)) {
    return false;
  }
  const std::uint64_t grown[] = {0, kFirst, kFirst + prvsly::test::kInfoSector, kFirst + prvsly::test::kBackupSector};
  for (const auto &[at, sector] : before.Written()) {
    bool may_change = false;
    for (const std::uint64_t place : grown) {
      may_change = may_change || at == place;
    }
    if (!may_change && card.At(at) != sector) {
      return false;
    }
  }
  return true;
}

/** @brief Checks a grow stopped after each of its writes, and the grow after it. */
void TestInterrupted() {
  MemoryCard whole = Formatted(kLargerCard);
  const unsigned formatted = whole.Writes();
  static_cast<void>(GrowCardPartition(whole));
  const unsigned writes = whole.Writes() - formatted;
  bool consistent = true;
  bool finished = true;
  for (unsigned allowed = 0; allowed < writes; ++allowed) {
    MemoryCard card = Formatted(kLargerCard);
    const MemoryCard before = Formatted(kLargerCard);
    card.StopAfter(allowed);
    consistent = consistent && GrowCardPartition(card).growth == CardGrowth::Failed && Consistent(card, before);
    card.StopAfter(std::nullopt);
    finished = finished && GrowCardPartition(card).growth != CardGrowth::Failed &&
               PartitionSectors(card) == PartitionSectors(whole) && FileSystemSectors(card) == FileSystemSectors(whole) &&
               BackupSectors(card) == BackupSectors(whole);
  }
  Check(writes >= 4, kName, "a grow writes the MBR, the FSInfo sector, the backup and the boot sector");
  Check(consistent, kName, "a grow stopped after any of its writes fails, the file system within its partition and the "
                           "other sectors as before");
  Check(finished, kName, "the next grow, or the stopped one where it wrote the boot sector, ends where an uninterrupted one does");
}

}  // namespace

int main() {
  TestGrowsToTheCard();
  TestBounds();
  TestNotGrowable();
  TestFatTail();
  TestUnreadableSectors();
  TestInterrupted();
  return prvsly::test::Finish();
}
