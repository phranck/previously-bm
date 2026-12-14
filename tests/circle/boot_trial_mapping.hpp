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
constexpr unsigned kLength = 81920;
constexpr unsigned kCapacity = kFirst + 4 * kLength;
constexpr unsigned kBoot = 0;  ///< Host FatFs SD.
constexpr unsigned kData = 2;  ///< Host FatFs USB. Leave SD2 unassigned.
using Sector = std::array<std::uint8_t, kCardSectorBytes>;

/// On the host, the expected device and inode come from the creator's still-open file.
struct Identity {
  std::uint64_t device{};
  std::uint64_t instance{};
  bool operator==(const Identity &) const = default;
};

/// Observations must be independent of the requested default. Missing differs from zero.
struct BootReport {
  Identity medium{};
  std::optional<std::uint32_t> partition{};
  std::optional<std::uint32_t> tryboot{};
};

/// Check the exact partition map and both FAT boot records before exposing any volume.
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
  explicit Volumes(CardDisk &disk) : m_disk(disk) {}

  /// The first callback reads the selector through its bounded read-only window.
  /// The second mounts both selected volumes read-only and verifies their roles.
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

  [[nodiscard]] bool Writable(unsigned drive) const { return m_ready && drive == kData; }

  [[nodiscard]] emmc::Region Region(unsigned drive) const {
    return drive == kBoot ? m_boot : drive == kData ? m_data : emmc::Region{};
  }

  /// Refuse invalid counts before multiplying or constructing a span over a FatFs buffer.
  [[nodiscard]] bool Fits(unsigned drive, std::uint64_t sector, std::uint64_t count) const {
    const auto area = Region(drive);
    return count <= std::numeric_limits<std::size_t>::max() / kCardSectorBytes &&
           area.Contains(sector, static_cast<std::size_t>(count) * kCardSectorBytes);
  }

  bool Read(unsigned drive, std::uint64_t sector, std::span<std::uint8_t> bytes) {
    const auto area = Region(drive);
    return area.Contains(sector, bytes.size()) && emmc::Read(m_disk, area, static_cast<unsigned>(sector), bytes);
  }

  bool Write(unsigned drive, std::uint64_t sector, std::span<const std::uint8_t> bytes) {
    return Writable(drive) && m_data.Contains(sector, bytes.size()) &&
           emmc::Write(m_disk, m_data, static_cast<unsigned>(sector), bytes);
  }

private:
  CardDisk &m_disk;
  emmc::Region m_boot{};
  emmc::Region m_data{};
  bool m_ready = false;
};

}  // namespace prvsly::trial
#endif
