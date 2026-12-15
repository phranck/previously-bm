/**
 * @file boot_trial_mapping.hpp
 * @brief Host qualification of the four-entry fixture in scripts/build/boot_trial.py.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */
#ifndef PRVSLY_TESTS_CIRCLE_BOOT_TRIAL_MAPPING_HPP_
#define PRVSLY_TESTS_CIRCLE_BOOT_TRIAL_MAPPING_HPP_

#include "core/storage/emmc_runtime.hpp"
#include "core/storage/little_endian.hpp"

#include <array>
#include <limits>
#include <optional>
#include <string_view>

namespace prvsly::trial {

/// Fixed geometry of this experiment only. No eMMC allocation and no free MBR entry.
constexpr unsigned kFirst = 8192;
constexpr unsigned kLength = 81920;  ///< Sector count of each FAT32 partition.
constexpr unsigned kCapacity = kFirst + 4 * kLength;  ///< Total fixture sectors, including the space before the selector.
constexpr unsigned kBoot = 0;  ///< Host FatFs SD.
constexpr unsigned kData = 2;  ///< Host FatFs USB. Leave SD2 unassigned.
/// One complete sector of the host image.
using Sector = std::array<std::uint8_t, kCardSectorBytes>;

/// On the host, the expected device and inode come from the creator's still-open file.
struct Identity {
  std::uint64_t device{};  ///< Host file system device identifier.
  std::uint64_t instance{};  ///< Inode of the open image on that device.
  /// @brief Compare both file identifiers. @return True only for the same device and inode.
  bool operator==(const Identity &) const = default;
};

/// Observations must be independent of the requested default. Missing differs from zero.
struct BootReport {
  Identity medium{};  ///< Image from which the boot observation was made.
  std::optional<std::uint32_t> partition{};  ///< One-based boot slot partition number, 2 or 3.
  std::optional<std::uint32_t> tryboot{};  ///< Observed bootloader flag, 0 for normal or 1 for trial.
};

/// @brief Check the MBR and every primary and backup FAT boot record.
/// @param disk Snapshot of the four-partition experiment.
/// @return True only for the complete expected layout.
inline bool Geometry(CardDisk &disk) {
  Sector mbr{};
  if (disk.Sectors() != kCapacity || !disk.Read(0, mbr) || GetLittleEndian<unsigned>(mbr, 440) != 0x41425453U ||
      GetLittleEndian<std::uint16_t>(mbr, 510) != 0xaa55) {
    return false;
  }
  for (unsigned index = 0; index < 4; ++index) {
    const auto entry = 446 + index * 16;
    const auto first = kFirst + index * kLength;
    // Compare with trusted offsets before using them. Never add two on-disk unsigned fields.
    if (GetLittleEndian<unsigned>(mbr, entry) != 0xffffff00U || GetLittleEndian<unsigned>(mbr, entry + 4) != 0xffffff0cU ||
        GetLittleEndian<unsigned>(mbr, entry + 8) != first || GetLittleEndian<unsigned>(mbr, entry + 12) != kLength) {
      return false;
    }
    Sector boot{}, backup{};
    if (!disk.Read(first, boot) || !disk.Read(first + 6, backup) || boot != backup ||
        GetLittleEndian<std::uint16_t>(boot, 510) != 0xaa55 || GetLittleEndian<std::uint16_t>(boot, 11) != kCardSectorBytes ||
        boot.at(13) != 1 || GetLittleEndian<std::uint16_t>(boot, 14) != 32 || boot.at(16) != 2 ||
        GetLittleEndian<unsigned>(boot, 17) != 0 || GetLittleEndian<std::uint16_t>(boot, 22) != 0 ||
        GetLittleEndian<unsigned>(boot, 28) != first || GetLittleEndian<unsigned>(boot, 32) != kLength ||
        GetLittleEndian<unsigned>(boot, 36) != 630 || GetLittleEndian<unsigned>(boot, 44) != 2 ||
        GetLittleEndian<std::uint16_t>(boot, 48) != 1 || GetLittleEndian<std::uint16_t>(boot, 50) != 6 ||
        GetLittleEndian<unsigned>(boot, 67) != first) {
      return false;
    }
  }
  return true;
}

/// The owner supplies a verified snapshot held exclusively until all volumes are unmounted.
/// Every failed bind revokes the old mapping. Only the data volume can accept writes.
class Volumes {
public:
  /// @brief Start with no mappings. @param disk Snapshot kept alive by the caller.
  explicit Volumes(CardDisk &disk) : m_disk(disk) {}

  /// @brief Revoke the old mapping and qualify the observed boot before allowing data writes.
  /// @tparam Selector Callable returning the selector contents.
  /// @tparam Probe Callable checking both volume roles.
  /// @param expected Identity held by the image creator.
  /// @param report Observed medium, boot partition and trial flag.
  /// @param normal Partition configured as the normal boot slot.
  /// @param read_selector Read the bounded selector partition through the boot drive.
  /// @param probe Mount both mapped volumes read-only and check their contents.
  /// @return True only after validating identity, layout, selector and volume roles.
  template <typename Selector, typename Probe>
  bool Bind(Identity expected, const BootReport &report, unsigned normal, Selector read_selector, Probe probe) {
    m_boot = {};
    m_data = {};
    m_ready = false;
    if (!expected.device || !expected.instance || report.medium != expected || !report.partition || !report.tryboot ||
        *report.tryboot > 1 || (normal != 2 && normal != 3) || *report.partition != (*report.tryboot ? 5 - normal : normal) ||
        !Geometry(m_disk)) {
      return false;
    }
    m_boot = {kFirst, kLength};
    const std::string_view wanted = normal == 2 ? "[all]\ntryboot_a_b=1\nboot_partition=2\n[tryboot]\nboot_partition=3\n"
                                                : "[all]\ntryboot_a_b=1\nboot_partition=3\n[tryboot]\nboot_partition=2\n";
    if (read_selector() != wanted) {
      m_boot = {};
      return false;
    }
    m_boot = {kFirst + (*report.partition - 1) * kLength, kLength};
    m_data = {kFirst + 3 * kLength, kLength};
    if (!probe()) {
      m_boot = {};
      m_data = {};
      return false;
    }
    m_ready = true;
    return true;
  }

  /// @brief Check the write permission of a mapped drive.
  /// @param drive Host FatFs drive index.
  /// @return True only for the data drive after successful binding.
  [[nodiscard]] bool Writable(unsigned drive) const { return m_ready && drive == kData; }

  /// @brief Look up a sector window.
  /// @param drive Host FatFs drive index.
  /// @return The current extent or an empty region for an unmapped drive.
  [[nodiscard]] emmc::Region Region(unsigned drive) const {
    return drive == kBoot ? m_boot : drive == kData ? m_data : emmc::Region{};
  }

  /// @brief Validate the transfer before sizing the FatFs buffer.
  /// @param drive Host FatFs drive index.
  /// @param sector First sector relative to the mapped volume.
  /// @param count Number of sectors requested.
  /// @return True if the byte count is representable and the whole transfer fits.
  [[nodiscard]] bool Fits(unsigned drive, std::uint64_t sector, std::uint64_t count) const {
    const auto area = Region(drive);
    return count <= std::numeric_limits<std::size_t>::max() / kCardSectorBytes &&
           area.Contains(sector, static_cast<std::size_t>(count) * kCardSectorBytes);
  }

  /// @brief Read from the current extent.
  /// @param drive Host FatFs drive index.
  /// @param sector First sector relative to the mapped volume.
  /// @param bytes Destination buffer.
  /// @return True if the complete bounded read succeeds.
  bool Read(unsigned drive, std::uint64_t sector, std::span<std::uint8_t> bytes) {
    const auto area = Region(drive);
    return area.Contains(sector, bytes.size()) && emmc::Read(m_disk, area, static_cast<unsigned>(sector), bytes);
  }

  /// @brief Write only within the qualified data volume.
  /// @param drive Host FatFs drive index.
  /// @param sector First sector relative to the data partition.
  /// @param bytes Source buffer.
  /// @return True if the write is permitted and completes.
  bool Write(unsigned drive, std::uint64_t sector, std::span<const std::uint8_t> bytes) {
    return Writable(drive) && m_data.Contains(sector, bytes.size()) &&
           emmc::Write(m_disk, m_data, static_cast<unsigned>(sector), bytes);
  }

private:
  CardDisk &m_disk;  ///< Exclusively held snapshot supplied by the owner.
  emmc::Region m_boot{};  ///< Selector during binding, then the selected boot slot.
  emmc::Region m_data{};  ///< Fourth partition during probing and after a successful bind.
  bool m_ready = false;  ///< True only after both read-only probes succeed.
};

}  // namespace prvsly::trial
#endif
