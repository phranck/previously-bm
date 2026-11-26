/**
 * @file system_removal.hpp
 * @brief The removal of a system's disk that a fetch wrote, so a device check that fetched a system leaves the card as it found it.
 *
 * Only a test build removes a system's disk (`POST /api/test/remove-system`
 * in `test_routes.hpp`). The removal goes through the disk routes' store, so
 * `system_removal_test.cpp` tests it on the host with the store in memory.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_TEST_SYSTEM_REMOVAL_HPP_
#define PRVSLY_INTERFACE_ADMIN_TEST_SYSTEM_REMOVAL_HPP_

#include "interface/admin-disks/disk_store.hpp"
#include "interface/admin-disks/known_systems.hpp"

#include <cstdint>

namespace prvsly::admin {

/** @brief What came of removing a system's disk. */
enum class SystemRemoval : std::uint8_t {
  kRemoved,   ///< The disk is gone.
  kAbsent,    ///< The card holds no disk under the system's own name, `/disks/<identifier>.dd`.
  kInADrive,  ///< The disk is in one of the NeXT's drives, so the emulator may read it, and it stays.
  kFailed,    ///< The card would not delete it.
};

/**
 * @brief Removes the disk a fetch of a system wrote, `NamedDiskPath()`, unless a drive holds it.
 * @param store The machine.
 * @param system The system.
 * @return What came of it. A disk the system has elsewhere, in the folder its archive unpacks into, is not looked at, so that is `kAbsent` as well.
 */
[[nodiscard]] SystemRemoval RemoveSystemDisk(DiskStore &store, const KnownSystem &system);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_TEST_SYSTEM_REMOVAL_HPP_
