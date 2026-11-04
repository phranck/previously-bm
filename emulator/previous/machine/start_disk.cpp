/**
 * @file start_disk.cpp
 * @brief Whether a drive holds the disk the NeXT is set to start from: see
 *        `start_disk.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/start_disk.hpp"

#include <algorithm>
#include <cstddef>
#include <span>

namespace prvsly::machine {

namespace {

/**
 * @brief Whether any of some drives holds a disk.
 * @param drives The drives.
 * @param first The first one's place in the Disks panel's list.
 * @param count How many follow from there, the first included.
 * @return `true` if one of them does (`HoldsDisk()`).
 */
bool AnyHoldsDisk(const Drives &drives, std::size_t first, std::size_t count) {
  return std::ranges::any_of(std::span{drives}.subspan(first, count), HoldsDisk);
}

}  // namespace

bool HoldsDisk(const DriveSettings &drive) {
  // A SCSI target is never connected and an optical or floppy drive is of
  // no kind (`DriveSettings`), so either says the drive is there.
  return drive.inserted && (drive.device != next::ScsiDevice::None || drive.connected);
}

std::optional<prvsly_start_disk> MissingStartDisk(next::BootDevice start, const Drives &drives) {
  switch (start) {
    case next::BootDevice::ScsiDisk:
      return AnyHoldsDisk(drives, 0, next::kScsiTargets) ? std::nullopt : std::optional{PRVSLY_START_DISK_SCSI};
    case next::BootDevice::OpticalDisk:
      return AnyHoldsDisk(drives, next::kFirstOpticalDrive, next::kOpticalDrives) ? std::nullopt
                                                                                  : std::optional{PRVSLY_START_DISK_OPTICAL};
    case next::BootDevice::FloppyDisk:
      return AnyHoldsDisk(drives, next::kFirstFloppyDrive, next::kFloppyDrives) ? std::nullopt
                                                                                : std::optional{PRVSLY_START_DISK_FLOPPY};
    case next::BootDevice::RomMonitor:
    case next::BootDevice::Network:
      break;
  }
  return std::nullopt;
}

}  // namespace prvsly::machine
