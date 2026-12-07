/**
 * @file memory_card.cpp
 * @brief The card in memory of `memory_card.hpp`.
 *
 * The boot sector's fields are those FatFs's `ff.c` checks before it mounts FAT32, by the names it gives them.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/storage/memory_card.hpp"

#include "core/storage/little_endian.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly::test {

namespace {

/// One sector's bytes.
using Sector = std::array<std::uint8_t, kCardSectorBytes>;

/// The MBR's first partition entry's type: byte `450`.
constexpr std::size_t kMbrPartitionType = 450;
/// The MBR's first partition entry's first sector: bytes `454` to `457`.
constexpr std::size_t kMbrPartitionFirst = 454;
/// FAT32 addressed by LBA: `0x0C`.
constexpr std::uint8_t kFat32Lba = 0x0C;
/// Where the MBR and a boot sector hold their signature: byte `510`.
constexpr std::size_t kSignature = 510;
/// The signature's two bytes.
constexpr std::array<std::uint8_t, 2> kSignatureBytes = {0x55, 0xAA};

/// The jump a FAT boot sector starts with, which FatFs looks for: `0xEB 0x58 0x90`.
constexpr std::array<std::uint8_t, 3> kJump = {0xEB, 0x58, 0x90};
constexpr std::size_t kBytesPerSector = 11;     ///< `BPB_BytsPerSec`, 16 bits.
constexpr std::size_t kSectorsPerCluster = 13;  ///< `BPB_SecPerClus`, 8 bits.
constexpr std::size_t kReservedSectors = 14;    ///< `BPB_RsvdSecCnt`, 16 bits.
constexpr std::size_t kFatCount = 16;           ///< `BPB_NumFATs`, 8 bits.
constexpr std::size_t kMedia = 21;              ///< `BPB_Media`, 8 bits.
constexpr std::size_t kHiddenSectors = 28;      ///< `BPB_HiddSec`, 32 bits.
constexpr std::size_t kFatSectors = 36;         ///< `BPB_FATSz32`, 32 bits.
constexpr std::size_t kRootCluster = 44;        ///< `BPB_RootClus32`, 32 bits.
constexpr std::size_t kInfoSectorField = 48;    ///< `BPB_FSInfo32`, 16 bits.
constexpr std::size_t kBackupSectorField = 50;  ///< `BPB_BkBootSec32`, 16 bits.
constexpr std::size_t kBootSignature = 66;      ///< `BS_BootSig32`, 8 bits.
constexpr std::size_t kFileSystemType = 82;     ///< `BS_FilSysType32`, 8 characters.
constexpr std::uint8_t kFixedMedia = 0xF8;      ///< `BPB_Media` of a fixed disk.
constexpr std::uint8_t kExtendedBoot = 0x29;    ///< `BS_BootSig32`: the fields after it are there.
constexpr std::string_view kFat32Type = "FAT32   ";  ///< `BS_FilSysType32`, padded to 8 characters.
constexpr std::uint8_t kFats = 2;               ///< Two FATs, as the image has.
constexpr std::uint32_t kRootFolderCluster = 2; ///< The root folder's cluster, the first.

constexpr std::size_t kInfoLead = 0;              ///< `FSI_LeadSig`.
constexpr std::size_t kInfoStruct = 484;          ///< `FSI_StrucSig`.
constexpr std::size_t kInfoNextFree = 492;        ///< `FSI_Nxt_Free`.
constexpr std::size_t kInfoTrail = 508;           ///< The trailing signature.
constexpr std::uint32_t kInfoLeadValue = 0x41615252;   ///< "RRaA".
constexpr std::uint32_t kInfoStructValue = 0x61417272; ///< "rrAa".
constexpr std::uint32_t kInfoTrailValue = 0xAA550000;  ///< The trailing signature's value.
constexpr std::uint32_t kUnknown = 0xFFFFFFFF;         ///< `FSI_Nxt_Free` with no hint.

constexpr std::uint32_t kFatMediaEntry = 0x0FFFFFF8;  ///< FAT entry 0: the media byte, its other bits set.
constexpr std::uint32_t kFatEndOfChain = 0x0FFFFFFF;  ///< FAT entries 1 and of the root folder: an end of chain.
constexpr std::size_t kFatEntryBytes = 4;             ///< A FAT32 entry's bytes.

/**
 * @brief Writes a sector into the card, which the card's formatting does whatever writes a test allows later.
 * @param card The card.
 * @param at The sector.
 * @param sector Its bytes.
 */
void Store(MemoryCard &card, std::uint64_t at, const Sector &sector) { static_cast<void>(card.Write(at, sector)); }

}  // namespace

bool MemoryCard::Read(std::uint64_t first, std::span<std::uint8_t> bytes) {
  const std::uint64_t count = bytes.size() / kCardSectorBytes;
  const bool bad = m_bad_sector.has_value() && *m_bad_sector >= first && *m_bad_sector < first + count;
  if (m_fail_reads || bad || first + count > m_sectors) {
    return false;
  }
  for (std::uint64_t index = 0; index < count; ++index) {
    const Sector sector = At(first + index);
    std::ranges::copy(sector, bytes.subspan(index * kCardSectorBytes, kCardSectorBytes).begin());
  }
  return true;
}

bool MemoryCard::Write(std::uint64_t first, std::span<const std::uint8_t> bytes) {
  const std::uint64_t count = bytes.size() / kCardSectorBytes;
  if (first + count > m_sectors || m_writes_left == 0U) {
    return false;
  }
  if (m_writes_left.has_value()) {
    --*m_writes_left;
  }
  ++m_writes;
  for (std::uint64_t index = 0; index < count; ++index) {
    Sector sector{};
    std::ranges::copy(bytes.subspan(index * kCardSectorBytes, kCardSectorBytes), sector.begin());
    if (std::ranges::all_of(sector, [](std::uint8_t byte) { return byte == 0; })) {
      m_written.erase(first + index);
    } else {
      m_written[first + index] = sector;
    }
  }
  return true;
}

std::array<std::uint8_t, kCardSectorBytes> MemoryCard::At(std::uint64_t at) const {
  const auto found = m_written.find(at);
  return found == m_written.end() ? Sector{} : found->second;
}

void FormatMemoryCard(MemoryCard &card, const MemoryCardLayout &layout) {
  Sector mbr{};
  mbr.at(kMbrPartitionType) = kFat32Lba;
  PutLittleEndian<std::uint32_t>(mbr, kMbrPartitionFirst, layout.partition_first);
  PutLittleEndian<std::uint32_t>(mbr, kMbrPartitionSectors, layout.partition_sectors);
  std::ranges::copy(kSignatureBytes, mbr.begin() + kSignature);
  Store(card, 0, mbr);

  Sector boot{};
  std::ranges::copy(kJump, boot.begin());
  PutLittleEndian<std::uint16_t>(boot, kBytesPerSector, static_cast<std::uint16_t>(kCardSectorBytes));
  boot.at(kSectorsPerCluster) = layout.cluster_sectors;
  PutLittleEndian<std::uint16_t>(boot, kReservedSectors, layout.reserved);
  boot.at(kFatCount) = kFats;
  boot.at(kMedia) = kFixedMedia;
  PutLittleEndian<std::uint32_t>(boot, kHiddenSectors, layout.partition_first);
  PutLittleEndian<std::uint32_t>(boot, kBootTotalSectors, layout.partition_sectors);
  PutLittleEndian<std::uint32_t>(boot, kFatSectors, layout.fat_sectors);
  PutLittleEndian<std::uint32_t>(boot, kRootCluster, kRootFolderCluster);
  PutLittleEndian<std::uint16_t>(boot, kInfoSectorField, kInfoSector);
  PutLittleEndian<std::uint16_t>(boot, kBackupSectorField, kBackupSector);
  boot.at(kBootSignature) = kExtendedBoot;
  std::ranges::copy(kFat32Type, boot.begin() + kFileSystemType);
  std::ranges::copy(kSignatureBytes, boot.begin() + kSignature);
  Store(card, layout.partition_first, boot);
  Store(card, std::uint64_t{layout.partition_first} + kBackupSector, boot);

  const std::uint64_t data_start = layout.reserved + std::uint64_t{kFats} * layout.fat_sectors;
  const std::uint64_t clusters = (layout.partition_sectors - data_start) / layout.cluster_sectors;
  Sector info{};
  PutLittleEndian<std::uint32_t>(info, kInfoLead, kInfoLeadValue);
  PutLittleEndian<std::uint32_t>(info, kInfoStruct, kInfoStructValue);
  PutLittleEndian<std::uint32_t>(info, kInfoFreeCount, static_cast<std::uint32_t>(clusters - 1));
  PutLittleEndian<std::uint32_t>(info, kInfoNextFree, kUnknown);
  PutLittleEndian<std::uint32_t>(info, kInfoTrail, kInfoTrailValue);
  Store(card, std::uint64_t{layout.partition_first} + kInfoSector, info);

  Sector fat{};
  PutLittleEndian<std::uint32_t>(fat, 0, kFatMediaEntry);
  PutLittleEndian<std::uint32_t>(fat, kFatEntryBytes, kFatEndOfChain);
  PutLittleEndian<std::uint32_t>(fat, kRootFolderCluster * kFatEntryBytes, kFatEndOfChain);
  for (std::uint64_t copy = 0; copy < kFats; ++copy) {
    Store(card, layout.partition_first + layout.reserved + copy * layout.fat_sectors, fat);
  }
}

}  // namespace prvsly::test
