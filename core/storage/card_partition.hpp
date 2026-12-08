/**
 * @file card_partition.hpp
 * @brief Grows the card's one FAT32 partition, and its file system, to the size of the card.
 *
 * Raspberry Pi Imager writes the release's card image (`scripts/build/card_image.py`) as it is, so the partition
 * starts as long as the image on any card. The image's FAT is long enough for a partition of the largest size an MBR
 * holds, so growing writes no cluster and moves nothing: it zeroes the FAT's entries past the file system's end where
 * they are not zero yet, lengthens the partition in the MBR, and lengthens the file system in its boot sector, its
 * backup and its FSInfo sector, in an order that leaves a card FatFs and a computer read, with every file as it was,
 * after any of these writes (`GrowCardPartition()`).
 *
 * Pure computation over a `CardDisk`, so `core/storage/card_partition_test.cpp` tests it on the host, and
 * `tests/circle/fatfs_card_partition_test.cpp` mounts what it grew with Circle's FatFs.
 * `boards/raspberry-pi/storage/card_growth.hpp` runs it on the Pi's card before FatFs mounts it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_STORAGE_CARD_PARTITION_HPP_
#define PRVSLY_CORE_STORAGE_CARD_PARTITION_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly {

/// The bytes of a sector, in which the MBR and FAT count: `512`.
inline constexpr std::size_t kCardSectorBytes = 512;

/**
 * @brief A card read and written in whole sectors of `kCardSectorBytes`.
 *
 * The Pi's is Circle's block device of the card (`boards/raspberry-pi/storage/card_growth.cpp`); the tests' is in
 * memory.
 */
class CardDisk {
public:
  CardDisk() = default;
  virtual ~CardDisk() = default;

  /**
   * @brief How long the card is.
   * @return Its sectors; `0` if it can't say, which grows nothing.
   */
  [[nodiscard]] virtual std::uint64_t Sectors() const = 0;

  /**
   * @brief Reads whole sectors.
   * @param first The first sector to read.
   * @param bytes Where they go: a whole number of sectors.
   * @return `true` if all of them were read; `false` otherwise.
   */
  [[nodiscard]] virtual bool Read(std::uint64_t first, std::span<std::uint8_t> bytes) = 0;

  /**
   * @brief Writes whole sectors.
   * @param first The first sector to write.
   * @param bytes What to write: a whole number of sectors.
   * @return `true` if all of them were written; `false` otherwise.
   */
  [[nodiscard]] virtual bool Write(std::uint64_t first, std::span<const std::uint8_t> bytes) = 0;

protected:
  // Copies and moves belong to a derived class alone, so a card is never sliced through this one (C.67).
  /** @brief Copies a derived card's base. @param other The card copied. */
  CardDisk(const CardDisk &other) = default;
  /** @brief Copies a derived card's base. @param other The card copied. @return This card. */
  CardDisk &operator=(const CardDisk &other) = default;
  /** @brief Moves a derived card's base. @param other The card moved. */
  CardDisk(CardDisk &&other) = default;
  /** @brief Moves a derived card's base. @param other The card moved. @return This card. */
  CardDisk &operator=(CardDisk &&other) = default;
};

/** @brief How `GrowCardPartition()` ended. */
enum class CardGrowth {
  /// The card holds something other than one FAT32 partition inside it, with a file system that fits it, so nothing
  /// was written. The default.
  NotGrowable,
  /// The file system already reaches the end of the card, or as far as its FAT reaches, so nothing was written.
  Whole,
  /// The partition and its file system now reach the end of the card, or as far as the FAT reaches.
  Grown,
  /// A sector could not be read or written. The card still holds every file, and the next start tries again.
  Failed,
};

/** @brief What `GrowCardPartition()` did, for the log. */
struct CardGrowthReport {
  CardGrowth growth = CardGrowth::NotGrowable;  ///< How it ended; `CardGrowth::NotGrowable` by default.
  /// The file system's sectors before; `0` by default, and where the card holds no file system it grows.
  std::uint64_t sectors_before = 0;
  /// The file system's sectors after; `0` by default, and where the card holds no file system it grows.
  std::uint64_t sectors_after = 0;
};

/**
 * @brief Grows the card's partition and its FAT32 file system to the end of the card, as far as the FAT reaches.
 *
 * It grows a card whose MBR names one partition alone, of type `0x0C` (FAT32 addressed by LBA), holding FAT32 with
 * `kCardSectorBytes` sectors and no more sectors than the partition. The partition grows to the end of the card, at
 * most to the end of the 32-bit sector numbers an MBR holds, and at most as far as the file system's FAT has entries
 * for. A computer sizes the FAT for its volume and rounds it up, so such a FAT has spare entries past the volume's
 * end only in its last sectors. On a card longer than its partition, such a file system grows by the clusters those
 * spare entries stand for, and no further.
 *
 * The writes come in this order, and the card is a FAT32 card with every file as it was after each of them, so an
 * interrupted grow loses nothing and the next call finishes it:
 *
 * 1. The FAT entries past the file system's last cluster, up to the new last one, in every FAT, where they are not
 *    zero: nothing reads them while the file system ends before them.
 * 2. The partition's length in the MBR: the file system then still ends at or before the partition's end.
 * 3. The FSInfo sector's count of free clusters, as unknown: FatFs and a computer then count them in the FAT.
 * 4. The boot sector's backup, then the boot sector, with the new length: the boot sector's one write is what makes
 *    the new clusters part of the file system, and a computer's check can restore it from the backup.
 * 5. The FSInfo sector's count of free clusters, as the count before and the new clusters together, where it was
 *    known.
 *
 * No write reaches a cluster, a folder or a FAT entry of a cluster the file system holds.
 *
 * @param disk The card, before FatFs mounts it, since FatFs keeps the boot sector and the FAT in memory.
 * @return What it did, and the file system's length before and after.
 */
CardGrowthReport GrowCardPartition(CardDisk &disk);

}  // namespace prvsly

#endif  // PRVSLY_CORE_STORAGE_CARD_PARTITION_HPP_
