/**
 * @file system_removal.hpp
 * @brief The removal of a system's disk that a fetch wrote, and of a copy in the folder of copies, so a device check leaves the card as it found it.
 *
 * Only a test build removes either (`POST /api/test/remove-system` and
 * `POST /api/test/remove-backup` in `test_routes.hpp`). The removal goes
 * through the disk routes' store, so `system_removal_test.cpp` tests it on the
 * host with the store in memory.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_TEST_SYSTEM_REMOVAL_HPP_
#define PRVSLY_INTERFACE_ADMIN_TEST_SYSTEM_REMOVAL_HPP_

#include "interface/admin-disks/disk_store.hpp"
#include "interface/admin-disks/known_systems.hpp"

#include <cstdint>
#include <string_view>

namespace prvsly::admin {

/** @brief What came of removing a disk file: a system's fetched disk or a copy. */
enum class DiskFileRemoval : std::uint8_t {
  kRemoved,   ///< The file is gone.
  kAbsent,    ///< The card holds no such file: no disk under the system's own name, `/disks/<identifier>.dd`, or no copy of that name in `kBackupsPath`.
  kInADrive,  ///< The file is in one of the NeXT's drives, so the emulator may read it, and it stays.
  kFailed,    ///< The card would not delete it.
};

/**
 * @brief Removes the disk a fetch of a system wrote, `NamedDiskPath()`, unless a drive holds it.
 *
 * It reaches the card only through the store's `FileBytes()`, `ReadSlots()`
 * and `Remove()` of that one path. No folder, no other file, the emulator's
 * `previous.cfg` and the drives in it included, and no setting change.
 *
 * @param store The machine.
 * @param system The system.
 * @return What came of it. A disk the system has elsewhere, in the folder its archive unpacks into, is not looked at, so that is `kAbsent` as well.
 */
[[nodiscard]] DiskFileRemoval RemoveSystemDisk(DiskStore &store, const KnownSystem &system);

/**
 * @brief Removes a copy from the folder of copies, `kBackupsPath`, unless a drive holds it.
 * @param store The machine.
 * @param name The copy's file name, which the route has checked: not empty, with no path separator and no `..`.
 * @return What came of it.
 */
[[nodiscard]] DiskFileRemoval RemoveBackupCopy(DiskStore &store, std::string_view name);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_TEST_SYSTEM_REMOVAL_HPP_
