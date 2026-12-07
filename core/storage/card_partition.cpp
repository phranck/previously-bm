/**
 * @file card_partition.cpp
 * @brief Grows the card's one FAT32 partition: see `card_partition.hpp`.
 *
 * The fields' places are those of Microsoft's FAT specification ("Microsoft Extensible Firmware Initiative FAT32 File
 * System Specification", version 1.03), by the names FatFs's `ff.c` gives them.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/storage/card_partition.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace prvsly {

namespace {

/// One sector's bytes.
using Sector = std::array<std::uint8_t, kCardSectorBytes>;

/// The MBR's sector: `0`, the card's first.
constexpr std::uint64_t kMbrSector = 0;
/// Where the MBR's first partition entry starts: byte `446`.
constexpr std::size_t kPartitionEntries = 446;
/// The bytes of one partition entry: `16`.
constexpr std::size_t kPartitionEntryBytes = 16;
/// The MBR's partition entries: `4`.
constexpr std::size_t kPartitionEntryCount = 4;
/// Where an entry holds its type: byte `4` of the entry.
constexpr std::size_t kEntryType = 4;
/// Where an entry holds its first sector: bytes `8` to `11` of the entry.
constexpr std::size_t kEntryFirst = 8;
/// Where an entry holds its sectors: bytes `12` to `15` of the entry.
constexpr std::size_t kEntrySectors = 12;
/// The type of an entry that names no partition: `0x00`.
constexpr std::uint8_t kNoPartition = 0x00;
/// The type of FAT32 addressed by LBA: `0x0C`, the partition `scripts/build/card_image.py` writes.
constexpr std::uint8_t kFat32Lba = 0x0C;
/// Where the MBR and a boot sector hold their signature: bytes `510` and `511`.
constexpr std::size_t kSignature = 510;
/// The signature, `0xAA55`.
constexpr std::uint16_t kSectorSignature = 0xAA55;
/// The sectors 32-bit sector numbers reach: `2^32`. The partition ends before it, so an MBR holds its end too.
constexpr std::uint64_t kMbrReach = std::uint64_t{1} << 32U;

/// Where a FAT32 boot sector holds its fields, by their names in FatFs's `ff.c`.
namespace boot {
constexpr std::size_t kBytesPerSector = 11;     ///< `BPB_BytsPerSec`, 16 bits.
constexpr std::size_t kSectorsPerCluster = 13;  ///< `BPB_SecPerClus`, 8 bits.
constexpr std::size_t kReservedSectors = 14;    ///< `BPB_RsvdSecCnt`, 16 bits.
constexpr std::size_t kFatCount = 16;           ///< `BPB_NumFATs`, 8 bits.
constexpr std::size_t kRootEntries = 17;        ///< `BPB_RootEntCnt`, 16 bits, `0` on FAT32.
constexpr std::size_t kTotalSectors16 = 19;     ///< `BPB_TotSec16`, 16 bits, `0` on FAT32.
constexpr std::size_t kFatSectors16 = 22;       ///< `BPB_FATSz16`, 16 bits, `0` on FAT32.
constexpr std::size_t kTotalSectors = 32;       ///< `BPB_TotSec32`, 32 bits.
constexpr std::size_t kFatSectors = 36;         ///< `BPB_FATSz32`, 32 bits.
constexpr std::size_t kInfoSector = 48;         ///< `BPB_FSInfo32`, 16 bits.
constexpr std::size_t kBackupSector = 50;       ///< `BPB_BkBootSec32`, 16 bits.
}  // namespace boot

/// Where the FSInfo sector holds its fields, by their names in FatFs's `ff.c`.
namespace info {
constexpr std::size_t kLeadSignature = 0;      ///< `FSI_LeadSig`, 32 bits.
constexpr std::size_t kStructSignature = 484;  ///< `FSI_StrucSig`, 32 bits.
constexpr std::size_t kFreeCount = 488;        ///< `FSI_Free_Count`, 32 bits.
constexpr std::size_t kTrailSignature = 508;   ///< The trailing signature, 32 bits.
constexpr std::uint32_t kLead = 0x41615252;    ///< `FSI_LeadSig`'s value, "RRaA".
constexpr std::uint32_t kStruct = 0x61417272;  ///< `FSI_StrucSig`'s value, "rrAa".
constexpr std::uint32_t kTrail = 0xAA550000;   ///< The trailing signature's value.
/// The count of free clusters that says it is unknown: `0xFFFFFFFF`, which has FatFs count them in the FAT.
constexpr std::uint32_t kUnknownFree = 0xFFFFFFFF;
}  // namespace info

/// The bytes of a FAT32 entry: `4`.
constexpr std::uint64_t kFatEntryBytes = 4;
/// The FAT's first two entries, which stand for no cluster: the first cluster is number `2`.
constexpr std::uint64_t kFirstCluster = 2;
/// The sectors the FAT's tail is read and written in at once: `128`, 64 KiB.
constexpr std::uint64_t kChunkSectors = 128;
/// The bits in a byte: `8`.
constexpr unsigned kByteBits = 8;

/** @brief The partition the MBR names. */
struct Partition {
  std::size_t entry = 0;     ///< Where its entry starts in the MBR, in bytes; `0` by default.
  std::uint64_t first = 0;   ///< Its first sector on the card; `0` by default.
  std::uint64_t sectors = 0; ///< Its sectors; `0` by default.
};

/** @brief A FAT32 file system's layout, from its boot sector, in sectors from the partition's start. */
struct Fat32Layout {
  std::uint64_t total = 0;            ///< `BPB_TotSec32`, the file system's sectors; `0` by default.
  std::uint64_t cluster_sectors = 0;  ///< `BPB_SecPerClus`; `0` by default.
  std::uint64_t reserved = 0;         ///< `BPB_RsvdSecCnt`, where the first FAT starts; `0` by default.
  std::uint64_t fats = 0;             ///< `BPB_NumFATs`; `0` by default.
  std::uint64_t fat_sectors = 0;      ///< `BPB_FATSz32`, each FAT's sectors; `0` by default.
  std::uint64_t info_sector = 0;      ///< `BPB_FSInfo32`, the FSInfo sector, `0` for none; `0` by default.
  std::uint64_t backup_sector = 0;    ///< `BPB_BkBootSec32`, the boot sector's backup, `0` for none; `0` by default.

  /** @brief Where the clusters start. @return The sector after the last FAT. */
  [[nodiscard]] std::uint64_t DataStart() const { return reserved + fats * fat_sectors; }

  /**
   * @brief How many clusters a file system of this layout holds.
   * @param sectors Its length.
   * @return Its whole clusters.
   */
  [[nodiscard]] std::uint64_t Clusters(std::uint64_t sectors) const { return (sectors - DataStart()) / cluster_sectors; }

  /** @brief How far the FAT reaches. @return The longest file system the FAT has entries for, in sectors. */
  [[nodiscard]] std::uint64_t FatReach() const {
    const std::uint64_t entries = fat_sectors * kCardSectorBytes / kFatEntryBytes;
    return DataStart() + (entries - kFirstCluster) * cluster_sectors;
  }
};

/**
 * @brief A little endian number in a sector.
 * @param bytes The sector.
 * @param at Its first byte.
 * @param size Its bytes, `1` to `4`.
 * @return The number.
 */
std::uint32_t Get(std::span<const std::uint8_t> bytes, std::size_t at, std::size_t size) {
  std::uint32_t value = 0;
  for (std::size_t index = size; index > 0; --index) {
    value = (value << kByteBits) | bytes[at + index - 1];
  }
  return value;
}

/**
 * @brief Writes a little endian number of 32 bits into a sector.
 * @param bytes The sector.
 * @param at Its first byte.
 * @param value The number.
 */
void Put32(std::span<std::uint8_t> bytes, std::size_t at, std::uint32_t value) {
  for (std::size_t index = 0; index < sizeof value; ++index) {
    bytes[at + index] = static_cast<std::uint8_t>(value >> (kByteBits * index));
  }
}

/**
 * @brief The one partition the MBR names, if it is FAT32 addressed by LBA.
 * @param mbr The card's first sector.
 * @return The partition; `std::nullopt` without the MBR's signature, with a second partition, or with one of another
 *         type.
 */
std::optional<Partition> OnePartition(const Sector &mbr) {
  if (Get(mbr, kSignature, sizeof kSectorSignature) != kSectorSignature) {
    return std::nullopt;
  }
  for (std::size_t index = 1; index < kPartitionEntryCount; ++index) {
    if (mbr.at(kPartitionEntries + index * kPartitionEntryBytes + kEntryType) != kNoPartition) {
      return std::nullopt;
    }
  }
  const Partition partition{.entry = kPartitionEntries,
                            .first = Get(mbr, kPartitionEntries + kEntryFirst, sizeof(std::uint32_t)),
                            .sectors = Get(mbr, kPartitionEntries + kEntrySectors, sizeof(std::uint32_t))};
  if (mbr.at(kPartitionEntries + kEntryType) != kFat32Lba || partition.first == 0 || partition.sectors == 0) {
    return std::nullopt;
  }
  return partition;
}

/**
 * @brief The layout of a FAT32 file system that fits its partition.
 * @param sector The partition's first sector.
 * @param partition_sectors The partition's sectors.
 * @return The layout; `std::nullopt` where the sector holds no FAT32 boot sector with `kCardSectorBytes` sectors, or
 *         one whose file system is longer than the partition or than its FAT reaches.
 */
std::optional<Fat32Layout> Fat32(const Sector &sector, std::uint64_t partition_sectors) {
  const Fat32Layout layout{.total = Get(sector, boot::kTotalSectors, sizeof(std::uint32_t)),
                           .cluster_sectors = sector.at(boot::kSectorsPerCluster),
                           .reserved = Get(sector, boot::kReservedSectors, sizeof(std::uint16_t)),
                           .fats = sector.at(boot::kFatCount),
                           .fat_sectors = Get(sector, boot::kFatSectors, sizeof(std::uint32_t)),
                           .info_sector = Get(sector, boot::kInfoSector, sizeof(std::uint16_t)),
                           .backup_sector = Get(sector, boot::kBackupSector, sizeof(std::uint16_t))};
  const bool fat32 = Get(sector, kSignature, sizeof kSectorSignature) == kSectorSignature &&
                     Get(sector, boot::kBytesPerSector, sizeof(std::uint16_t)) == kCardSectorBytes &&
                     Get(sector, boot::kRootEntries, sizeof(std::uint16_t)) == 0 &&
                     Get(sector, boot::kTotalSectors16, sizeof(std::uint16_t)) == 0 &&
                     Get(sector, boot::kFatSectors16, sizeof(std::uint16_t)) == 0;
  const bool cluster_ok = layout.cluster_sectors != 0 && (layout.cluster_sectors & (layout.cluster_sectors - 1)) == 0;
  if (!fat32 || !cluster_ok || layout.reserved == 0 || layout.fats == 0 || layout.fat_sectors == 0 ||
      layout.total > partition_sectors || layout.DataStart() >= layout.total || layout.total > layout.FatReach()) {
    return std::nullopt;
  }
  return layout;
}

/**
 * @brief Zeroes bytes of one FAT where they are not zero, a chunk of sectors at a time.
 * @param disk The card.
 * @param fat_first The FAT's first sector on the card.
 * @param begin The first byte to zero, from the FAT's start.
 * @param end The byte after the last, from the FAT's start.
 * @return Whether every chunk was read and, where it held a byte that was not zero, written.
 */
bool ZeroFatBytes(CardDisk &disk, std::uint64_t fat_first, std::uint64_t begin, std::uint64_t end) {
  std::vector<std::uint8_t> chunk(kChunkSectors * kCardSectorBytes);
  for (std::uint64_t sector = begin / kCardSectorBytes; sector * kCardSectorBytes < end; sector += kChunkSectors) {
    const std::uint64_t chunk_begin = sector * kCardSectorBytes;
    const std::uint64_t chunk_end = std::min(chunk_begin + chunk.size(), (end + kCardSectorBytes - 1) /
                                                                             kCardSectorBytes * kCardSectorBytes);
    const std::span<std::uint8_t> bytes = std::span{chunk}.first(chunk_end - chunk_begin);
    if (!disk.Read(fat_first + sector, bytes)) {
      return false;
    }
    const auto zero_from = bytes.begin() + static_cast<std::ptrdiff_t>(std::max(begin, chunk_begin) - chunk_begin);
    const auto zero_to = bytes.begin() + static_cast<std::ptrdiff_t>(std::min(end, chunk_end) - chunk_begin);
    if (std::all_of(zero_from, zero_to, [](std::uint8_t byte) { return byte == 0; })) {
      continue;
    }
    std::fill(zero_from, zero_to, std::uint8_t{0});
    if (!disk.Write(fat_first + sector, bytes)) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Sets the FSInfo sector's count of free clusters, where the sector holds its signatures.
 * @param disk The card.
 * @param at The FSInfo sector on the card.
 * @param free The count.
 * @return Whether the sector was read and, where it is an FSInfo sector, written.
 */
bool SetFreeClusters(CardDisk &disk, std::uint64_t at, std::uint32_t free) {
  Sector sector{};
  if (!disk.Read(at, sector)) {
    return false;
  }
  if (Get(sector, info::kLeadSignature, sizeof info::kLead) != info::kLead ||
      Get(sector, info::kStructSignature, sizeof info::kStruct) != info::kStruct ||
      Get(sector, info::kTrailSignature, sizeof info::kTrail) != info::kTrail) {
    return true;
  }
  Put32(sector, info::kFreeCount, free);
  return disk.Write(at, sector);
}

/**
 * @brief The FSInfo sector's count of free clusters.
 * @param disk The card.
 * @param at The FSInfo sector on the card.
 * @return The count; `info::kUnknownFree` where it can't be read or holds no FSInfo signatures.
 */
std::uint32_t FreeClusters(CardDisk &disk, std::uint64_t at) {
  Sector sector{};
  if (!disk.Read(at, sector) || Get(sector, info::kLeadSignature, sizeof info::kLead) != info::kLead ||
      Get(sector, info::kStructSignature, sizeof info::kStruct) != info::kStruct) {
    return info::kUnknownFree;
  }
  return Get(sector, info::kFreeCount, sizeof(std::uint32_t));
}

/**
 * @brief Lengthens the file system: its FSInfo count, its boot sector's backup and its boot sector, steps 3 to 5 of
 *        `GrowCardPartition()`.
 * @param disk The card.
 * @param first The partition's first sector on the card.
 * @param layout The file system's layout before.
 * @param boot_sector Its boot sector before.
 * @param sectors Its new length.
 * @return Whether every sector was read and written.
 */
bool LengthenFileSystem(CardDisk &disk, std::uint64_t first, const Fat32Layout &layout, Sector boot_sector,
                        std::uint64_t sectors) {
  const bool has_info = layout.info_sector != 0 && layout.info_sector < layout.reserved;
  const std::uint32_t free_before = has_info ? FreeClusters(disk, first + layout.info_sector) : info::kUnknownFree;
  if (has_info && !SetFreeClusters(disk, first + layout.info_sector, info::kUnknownFree)) {
    return false;
  }
  Put32(boot_sector, boot::kTotalSectors, static_cast<std::uint32_t>(sectors));
  const bool has_backup = layout.backup_sector != 0 && layout.backup_sector < layout.reserved;
  if ((has_backup && !disk.Write(first + layout.backup_sector, boot_sector)) ||
      !disk.Write(first, boot_sector)) {
    return false;
  }
  const std::uint64_t clusters_before = layout.Clusters(layout.total);
  if (!has_info || free_before > clusters_before) {
    return true;
  }
  const std::uint64_t free_after = free_before + layout.Clusters(sectors) - clusters_before;
  return SetFreeClusters(disk, first + layout.info_sector, static_cast<std::uint32_t>(free_after));
}

}  // namespace

CardGrowthReport GrowCardPartition(CardDisk &disk) {
  Sector mbr{};
  if (!disk.Read(kMbrSector, mbr)) {
    return {.growth = CardGrowth::Failed};
  }
  const std::optional<Partition> partition = OnePartition(mbr);
  if (!partition.has_value()) {
    return {};
  }
  Sector boot_sector{};
  if (!disk.Read(partition->first, boot_sector)) {
    return {.growth = CardGrowth::Failed};
  }
  const std::optional<Fat32Layout> layout = Fat32(boot_sector, partition->sectors);
  if (!layout.has_value()) {
    return {};
  }
  CardGrowthReport report{.growth = CardGrowth::Whole, .sectors_before = layout->total, .sectors_after = layout->total};
  const std::uint64_t card_end = std::min(disk.Sectors(), kMbrReach - 1);
  if (card_end <= partition->first) {
    return report;
  }
  const std::uint64_t sectors = std::min(card_end - partition->first, layout->FatReach());
  if (sectors <= layout->total && sectors <= partition->sectors) {
    return report;
  }
  report.growth = CardGrowth::Failed;
  if (sectors > layout->total) {
    const std::uint64_t begin = (layout->Clusters(layout->total) + kFirstCluster) * kFatEntryBytes;
    const std::uint64_t end = (layout->Clusters(sectors) + kFirstCluster) * kFatEntryBytes;
    for (std::uint64_t fat = 0; fat < layout->fats; ++fat) {
      if (!ZeroFatBytes(disk, partition->first + layout->reserved + fat * layout->fat_sectors, begin, end)) {
        return report;
      }
    }
  }
  if (sectors > partition->sectors) {
    Put32(mbr, partition->entry + kEntrySectors, static_cast<std::uint32_t>(sectors));
    if (!disk.Write(kMbrSector, mbr)) {
      return report;
    }
  }
  if (sectors > layout->total && !LengthenFileSystem(disk, partition->first, *layout, boot_sector, sectors)) {
    return report;
  }
  report.growth = CardGrowth::Grown;
  report.sectors_after = sectors;
  return report;
}

}  // namespace prvsly
