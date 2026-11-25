/**
 * @file disk_release.hpp
 * @brief Which known system a disk image on the card holds, read from the release file inside its UFS, whatever the image is named.
 *
 * Every NeXTSTEP and OPENSTEP disk names its release in the first line of
 * `/usr/lib/NextStep/software_version` (`kVersionFilePath`): `3.3` on
 * NeXTSTEP 3.3's, `OPENSTEP 4.2 for Mach` on OPENSTEP 4.2's.
 * `SystemOnDisk()` finds that file through `next::FindNextFile()` and asks
 * `FindSystemOfRelease()` which system of `kKnownSystems` the line names. The
 * image is only read, with a handle of its own (`DiskStore::ReadAt()`), so a
 * copy that runs is not disturbed.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_DISKS_DISK_RELEASE_HPP_
#define PRVSLY_INTERFACE_ADMIN_DISKS_DISK_RELEASE_HPP_

#include "core/next/next_ufs.hpp"
#include "interface/admin-disks/disk_store.hpp"
#include "interface/admin-disks/known_systems.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly::admin {

/** @brief A disk image on the card, read through the store and never written, as `next::FindNextFile()` reads one. */
class CardImage final : public next::ImageStorage {
public:
  /**
   * @brief The image at a path.
   * @param store The card; it outlives the image.
   * @param path The image's path; it outlives the image.
   */
  CardImage(DiskStore &store, std::string_view path) : m_pStore(&store), m_Path(path) {}

  /**
   * @brief Reads bytes of the image with a handle of its own (`DiskStore::ReadAt()`).
   * @param offset Where they start.
   * @param out Where they go.
   * @return `true` once @p out is filled; `false` if the image ends before that or cannot be read.
   */
  [[nodiscard]] bool Read(std::uint64_t offset, std::span<std::byte> out) override;

  /**
   * @brief Refuses every write, because the admin only looks into the image.
   * @return `false`, and the image is left as it is.
   */
  [[nodiscard]] bool Write(std::uint64_t /*offset*/, std::span<const std::byte> /*data*/) override;

private:
  DiskStore *m_pStore;      ///< The card; never null.
  std::string_view m_Path;  ///< The image's path.
};

/// The file whose first line names a NeXT disk's release:
/// `/usr/lib/NextStep/software_version`, the same on every release the table
/// knows.
inline constexpr std::string_view kVersionFilePath = "/usr/lib/NextStep/software_version";

/// How many bytes of the release file are read: `64`, more than the longest
/// first line the table's releases write (`OPENSTEP 4.2 for Mach`, 21
/// characters). A longer file is read only that far, which is enough, because
/// only its first line counts.
inline constexpr std::size_t kVersionReadBytes = 64;

/**
 * @brief The known system a disk image holds, by the release its version file names.
 * @param store The card the image is on.
 * @param image The image's path on the card.
 * @return The system of `kKnownSystems`; `nullptr` if the image cannot be read, is no NeXT disk with a UFS, has no `kVersionFilePath`, or the file's first line names no known system's release (`FindSystemOfRelease()`).
 */
[[nodiscard]] const KnownSystem *SystemOnDisk(DiskStore &store, std::string_view image);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_DISKS_DISK_RELEASE_HPP_
