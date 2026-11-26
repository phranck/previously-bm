/**
 * @file system_removal.cpp
 * @brief The removal of a system's disk: see `system_removal.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-test/system_removal.hpp"

#include "interface/admin-disks/card_layout.hpp"

#include <optional>

namespace prvsly::admin {

SystemRemoval RemoveSystemDisk(DiskStore &store, const KnownSystem &system) {
  const std::optional<TextLine> path = NamedDiskPath(system);
  if (!path || !store.FileBytes(path->View())) {
    return SystemRemoval::kAbsent;
  }
  if (InADrive(store.ReadSlots(), path->View())) {
    return SystemRemoval::kInADrive;
  }
  return store.Remove(path->View()) ? SystemRemoval::kRemoved : SystemRemoval::kFailed;
}

}  // namespace prvsly::admin
