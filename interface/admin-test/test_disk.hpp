/**
 * @file test_disk.hpp
 * @brief A disk image of zeros that a device check writes under a system's own name, so it can copy, insert and restore a disk that is its own and none of the owner's.
 *
 * Only a test build makes one (`POST /api/test/make-disk` in
 * `test_routes.hpp`), and `POST /api/test/remove-system` removes it again. The
 * image goes through the disk routes' store, so `test_disk_test.cpp` tests it
 * on the host with the store in memory.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_TEST_TEST_DISK_HPP_
#define PRVSLY_INTERFACE_ADMIN_TEST_TEST_DISK_HPP_

#include "core/next/next_folder.hpp"
#include "interface/admin-disks/disk_store.hpp"
#include "interface/admin-disks/known_systems.hpp"

#include <cstdint>

namespace prvsly::admin {

/// The size of a test disk: `16` MiB, so a copy of it takes the disk routes' copy job well over a hundred of the admin's turns at `kCopyPieceBytes` times `kCopyPiecesPerTick` each (`interface/admin-disks/copy_job.hpp`), and a request sent during a hold of the card still finds the copy running.
inline constexpr std::uint64_t kTestDiskBytes = std::uint64_t{16} * 1024 * 1024;

/** @brief What came of making a test disk. */
enum class TestDiskMaking : std::uint8_t {
  kMade,     ///< The system's own name, `/disks/<identifier>.dd`, holds `kTestDiskBytes` zeros.
  kPresent,  ///< The card holds a disk under that name already, or the folder the system's archive unpacks into, and nothing changed.
  kFailed,   ///< The card would not take the image, and nothing of it is left.
};

/**
 * @brief Writes `kTestDiskBytes` zeros to a system's own name, `NamedDiskPath()`, unless the card holds a disk of that system already.
 *
 * The image goes to `UnfinishedPath()` first and takes its name only whole, as
 * a fetch's disk does, so a card that runs out of room keeps no image under
 * the system's name. It is written in one go, which keeps the admin from its
 * other requests for as long as the card takes to write it.
 *
 * @param store The machine. No copy of the disk routes may run, because the image is written as the target of the store's copy (`DiskStore::OpenTarget()`), which closes the target a copy has open.
 * @param system The system whose name the image takes.
 * @param scratch Where the folder the system's archive unpacks into is listed, to see whether the card has it; its rows are lost.
 * @return What came of it. An existing file under the name, of any size, or an existing unpacked folder is `kPresent`, so the image never stands in for a disk the owner has.
 */
[[nodiscard]] TestDiskMaking MakeTestDisk(DiskStore &store, const KnownSystem &system, next::CardFolder &scratch);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_TEST_TEST_DISK_HPP_
