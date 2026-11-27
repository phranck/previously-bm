/**
 * @file system_removal.cpp
 * @brief The removal of a system's disk and of a copy: see `system_removal.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-test/system_removal.hpp"

#include "interface/admin-disks/card_layout.hpp"

#include <optional>

namespace prvsly::admin {

namespace {

/**
 * @brief Removes a file of the card unless a drive holds it.
 * @param store The machine.
 * @param path The file's path; `std::nullopt` for a name that makes no path.
 * @return `kAbsent` for no path or no such file, `kInADrive` for a file a drive holds, and otherwise whether the card deleted it.
 */
DiskFileRemoval RemoveUnlessHeld(DiskStore &store, const std::optional<TextLine> &path) {
  if (!path || !store.FileBytes(path->View())) {
    return DiskFileRemoval::kAbsent;
  }
  if (InADrive(store.ReadSlots(), path->View())) {
    return DiskFileRemoval::kInADrive;
  }
  return store.Remove(path->View()) ? DiskFileRemoval::kRemoved : DiskFileRemoval::kFailed;
}

}  // namespace

DiskFileRemoval RemoveSystemDisk(DiskStore &store, const KnownSystem &system) { return RemoveUnlessHeld(store, NamedDiskPath(system)); }

DiskFileRemoval RemoveBackupCopy(DiskStore &store, std::string_view name) { return RemoveUnlessHeld(store, PathIn(kBackupsPath, name)); }

}  // namespace prvsly::admin
