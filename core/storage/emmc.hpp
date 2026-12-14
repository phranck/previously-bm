/**
 * @file emmc.hpp
 * @brief A single, opt-in data partition after the release image.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */
#ifndef PRVSLY_CORE_STORAGE_EMMC_HPP_
#define PRVSLY_CORE_STORAGE_EMMC_HPP_

#include "core/storage/card_partition.hpp"
#include <array>
#include <optional>

namespace prvsly::emmc {
/// Disk sizes offered by the Cockpit, in MiB.
inline constexpr std::array<unsigned, 3> sizes{512, 1024, 2047};
/// Sectors in one MiB.
inline constexpr unsigned unit = 2048;
/// One bounded extent, measured in 512-byte sectors.
struct Region {
  unsigned first = 0;  ///< First physical sector.
  unsigned length = 0; ///< Sector count.
  /// Whether a nonempty whole-sector transfer fits.
  [[nodiscard]] bool Contains(std::uint64_t sector, std::size_t bytes) const {
    return bytes && bytes % kCardSectorBytes == 0 && sector < length &&
           bytes / kCardSectorBytes <= length - sector;
  }
};
/// The persistent layout. A zero target mask denotes FAT32.
struct Plan {
  unsigned capacity = 0; ///< Device sectors, including any fractional MiB.
  unsigned start = 0;    ///< First sector after the start volume.
  unsigned disk = 0;     ///< MiB per guest disk, zero for FAT32.
  unsigned targets = 0;  ///< Bit per assigned SCSI target.
  bool operator==(const Plan &) const = default;
  /// The second MBR entry, including one MiB for native disk descriptors.
  [[nodiscard]] Region Partition() const;
  /// A guest's extent or an empty region for an unassigned ID.
  [[nodiscard]] Region Guest(unsigned id) const;
};
/// No implicit retry, deletion, replacement or shrink.
enum class State { Unsafe, Available, Full, Interrupted, Ready };
/// Inspection result, including the only layout eligible for recovery after
/// interruption.
struct Layout {
  State state =
      State::Unsafe; ///< Unsafe until the complete boot layout is recognized.
  Plan plan{}; ///< Capacity and start are known even on a full release card.
  /// Select the lowest free IDs and reject impossible or changed requests.
  [[nodiscard]] std::optional<Plan> Offer(unsigned occupied, unsigned mib,
                                          unsigned count) const;
};
/// Read only. Reject unknown partition tables, inconsistent BPBs and damaged
/// descriptors.
Layout Inspect(CardDisk &disk);
/// Periodic UI yield. Returning false cancels before publication.
using Progress = bool (*)(bool formatting, unsigned percent);
/// Caller holds exclusive access after shutdown. Recheck the preview, verify
/// writes, publish MBR last.
bool Apply(CardDisk &disk, const Plan &plan, unsigned occupied, Progress progress = nullptr);
} // namespace prvsly::emmc
#endif
