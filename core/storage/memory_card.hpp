/**
 * @file memory_card.hpp
 * @brief A card in memory for the tests of `card_partition.hpp`, formatted as the release's card image lays it out.
 *
 * `FormatMemoryCard()` writes what `scripts/build/card_image.py` writes, to a smaller scale: an MBR with one FAT32
 * partition, and in it FAT32 whose FAT reaches further than the partition. Only the sectors written take memory, so a
 * test card can be as long as an MBR reaches. A test can stop it writing after a number of writes, as a card does
 * whose power goes. `core/storage/card_partition_test.cpp` and `tests/circle/fatfs_card_partition_test.cpp` use it;
 * no kernel builds it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_STORAGE_MEMORY_CARD_HPP_
#define PRVSLY_CORE_STORAGE_MEMORY_CARD_HPP_

#include "core/storage/card_partition.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <span>

namespace prvsly::test {

/** @brief How `FormatMemoryCard()` lays out the card. */
struct MemoryCardLayout {
  std::uint32_t partition_first = 8192;  ///< The partition's first sector: `8192` by default, as the image's.
  std::uint32_t partition_sectors = 0;   ///< The partition's sectors, and the file system's; `0` by default.
  std::uint8_t cluster_sectors = 1;      ///< A cluster's sectors: `1` by default.
  std::uint16_t reserved = 32;           ///< The sectors before the first FAT: `32` by default.
  std::uint32_t fat_sectors = 0;         ///< Each of the two FATs' sectors; `0` by default.
};

/** @brief A card in memory whose sectors are `0` until written. */
class MemoryCard final : public CardDisk {
public:
  /**
   * @brief An empty card.
   * @param sectors Its length.
   */
  explicit MemoryCard(std::uint64_t sectors) : m_sectors(sectors) {}

  /** @brief How long it is. @return Its sectors, as constructed. */
  [[nodiscard]] std::uint64_t Sectors() const override { return m_sectors; }

  /**
   * @brief Reads whole sectors.
   * @param first The first.
   * @param bytes Where they go.
   * @return `false` past the card's end, or once `FailReads()` was called; `true` otherwise.
   */
  [[nodiscard]] bool Read(std::uint64_t first, std::span<std::uint8_t> bytes) override;

  /**
   * @brief Writes whole sectors, and counts the write.
   * @param first The first.
   * @param bytes What to write.
   * @return `false`, writing nothing, past the card's end or once the writes `StopAfter()` allows are used;
   *         `true` otherwise.
   */
  [[nodiscard]] bool Write(std::uint64_t first, std::span<const std::uint8_t> bytes) override;

  /**
   * @brief Lets the card take this many more writes, and fail every one after.
   * @param writes The writes; `std::nullopt` for no end.
   */
  void StopAfter(std::optional<unsigned> writes) { m_writes_left = writes; }

  /** @brief Makes every read from now on fail. */
  void FailReads() { m_fail_reads = true; }

  /** @brief How many writes it took. @return The writes since it was constructed. */
  [[nodiscard]] unsigned Writes() const { return m_writes; }

  /**
   * @brief One sector, as a test reads it to check a field.
   * @param at The sector.
   * @return Its bytes, all `0` where it was never written.
   */
  [[nodiscard]] std::array<std::uint8_t, kCardSectorBytes> At(std::uint64_t at) const;

  /** @brief Every sector written, which two cards are compared by. @return The sectors, by number. */
  [[nodiscard]] const std::map<std::uint64_t, std::array<std::uint8_t, kCardSectorBytes>> &Written() const {
    return m_written;
  }

private:
  std::uint64_t m_sectors;  ///< Its length, from the constructor.
  /// The sectors written, by number; every other one is `0`. Empty at the start.
  std::map<std::uint64_t, std::array<std::uint8_t, kCardSectorBytes>> m_written{};
  std::optional<unsigned> m_writes_left{};  ///< The writes it still takes; no end by default.
  unsigned m_writes = 0;                    ///< The writes it took; `0` at the start.
  bool m_fail_reads = false;                ///< Whether reads fail; `false` by default.
};

/**
 * @brief Formats the card: an MBR with one FAT32 partition of type `0x0C`, and in it a FAT32 file system as long as
 *        the partition, with two FATs, an FSInfo sector, the boot sector's backup and an empty root folder.
 * @param card The card, empty.
 * @param layout Where the partition lies and how the file system is laid out.
 */
void FormatMemoryCard(MemoryCard &card, const MemoryCardLayout &layout);

/// FAT's field `BPB_TotSec32`, the file system's sectors: bytes `32` to `35` of the boot sector.
inline constexpr std::size_t kBootTotalSectors = 32;
/// The MBR's first partition entry's sectors: bytes `458` to `461` of the card's first sector.
inline constexpr std::size_t kMbrPartitionSectors = 458;
/// The FSInfo sector's count of free clusters, `FSI_Free_Count`: bytes `488` to `491`.
inline constexpr std::size_t kInfoFreeCount = 488;
/// Where `FormatMemoryCard()` puts the FSInfo sector: the partition's sector `1`.
inline constexpr std::uint32_t kInfoSector = 1;
/// Where it puts the boot sector's backup: the partition's sector `6`.
inline constexpr std::uint32_t kBackupSector = 6;

/**
 * @brief A little endian number of 32 bits in a sector.
 * @param sector The sector.
 * @param at Its first byte.
 * @return The number.
 */
std::uint32_t Get32(std::span<const std::uint8_t> sector, std::size_t at);

/**
 * @brief Writes a little endian number of 32 bits into a sector.
 * @param sector The sector.
 * @param at Its first byte.
 * @param value The number.
 */
void Put32(std::span<std::uint8_t> sector, std::size_t at, std::uint32_t value);

}  // namespace prvsly::test

#endif  // PRVSLY_CORE_STORAGE_MEMORY_CARD_HPP_
