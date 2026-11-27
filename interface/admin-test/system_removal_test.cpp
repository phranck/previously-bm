/**
 * @file system_removal_test.cpp
 * @brief Tests the removal of a system's disk and of a copy (`system_removal.hpp`): the fetched disk or the named copy goes, a file in a drive and every other file stay.
 *
 * The card is `MemoryDiskStore`. The route that asks for the removal is tested
 * in `test_routes_test.cpp` with a machine that only records what it was asked.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-disks/card_layout.hpp"
#include "interface/admin-disks/disk_store.hpp"
#include "interface/admin-disks/known_systems.hpp"
#include "interface/admin-disks/memory_disk_store.hpp"
#include "interface/admin-test/system_removal.hpp"

#include <cstddef>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::KnownSystem;
using prvsly::admin::MemoryDiskStore;
using prvsly::admin::RemoveBackupCopy;
using prvsly::admin::RemoveSystemDisk;
using prvsly::admin::DiskFileRemoval;
using prvsly::test::Check;

constexpr const char *kName = "system removal";
/// The system the tests remove: `kKnownSystems`' first, NeXTSTEP 2.2.
const KnownSystem &kSystem = prvsly::admin::kKnownSystems.front();
/// Where a fetch of `kSystem` puts its disk: `/disks/nextstep-2.2.dd`.
constexpr std::string_view kFetchedDisk = "/disks/nextstep-2.2.dd";
/// A disk of the same system that a person put on the card under a name of their own: `/disks/mine.dd`.
constexpr std::string_view kOtherDisk = "/disks/mine.dd";
/// What the disks hold in these tests: `"disk"`.
constexpr std::string_view kBytes = "disk";

void TestTheFetchedDiskGoes() {
  MemoryDiskStore store;
  store.Put(kFetchedDisk, kBytes);
  store.Put(kOtherDisk, kBytes);
  Check(RemoveSystemDisk(store, kSystem) == DiskFileRemoval::kRemoved, kName, "the disk a fetch wrote is removed");
  Check(!store.files.contains(kFetchedDisk), kName, "and is gone from the card");
  Check(store.files.contains(kOtherDisk), kName, "while a disk under another name stays");
}

void TestNoDiskIsAbsent() {
  MemoryDiskStore store;
  store.Put(kOtherDisk, kBytes);
  Check(RemoveSystemDisk(store, kSystem) == DiskFileRemoval::kAbsent, kName, "a card without the fetched disk has nothing to remove");
  Check(store.files.contains(kOtherDisk), kName, "and keeps what it holds");
}

void TestADiskInADriveStays() {
  MemoryDiskStore store;
  store.Put(kFetchedDisk, kBytes);
  static_cast<void>(store.RequestBoot(kFetchedDisk));
  Check(RemoveSystemDisk(store, kSystem) == DiskFileRemoval::kInADrive, kName, "the disk the NeXT boots is not removed");
  Check(store.files.contains(kFetchedDisk), kName, "and stays on the card");
}

/// The emulator's settings on the card, with the drives in them: `/previous.cfg`.
constexpr std::string_view kSettings = "/previous.cfg";
/// What the settings hold in these tests: a line that names the system's disk, as a drive's entry does.
constexpr std::string_view kSettingsBytes = "szImageName = /disks/nextstep-2.2.dd";

/**
 * @brief Tells whether two sets of drives are the same, drive by drive and field by field.
 * @param before The drives before the removal.
 * @param after The drives after it.
 * @return `true` when every drive has the same device, disk, protection and image.
 */
bool SameDrives(const prvsly::admin::Slots &before, const prvsly::admin::Slots &after) {
  for (std::size_t index = 0; index < before.size(); ++index) {
    const prvsly::admin::SlotState &was = before.at(index);
    const prvsly::admin::SlotState &is = after.at(index);
    if (was.device != is.device || was.inserted != is.inserted || was.write_protected != is.write_protected || was.image.View() != is.image.View()) {
      return false;
    }
  }
  return true;
}

void TestOnlyTheNamedDiskGoes() {
  MemoryDiskStore store;
  store.Put(kFetchedDisk, kBytes);
  const std::string unpacked = std::string(prvsly::admin::kDisksPath) + "/" + std::string(prvsly::admin::UnpackedFolderName(kSystem));
  const std::string unpacked_disk = unpacked + "/disk.dd";
  store.Put(unpacked_disk, kBytes);
  store.Put(kOtherDisk, kBytes);
  store.Put(kSettings, kSettingsBytes);
  static_cast<void>(store.RequestBoot(kOtherDisk));
  const auto folders = store.folders;
  const prvsly::admin::Slots drives = store.slots;
  const int boot_requests = store.boot_requests;
  Check(RemoveSystemDisk(store, kSystem) == DiskFileRemoval::kRemoved && !store.files.contains(kFetchedDisk), kName, "the system's named disk is removed");
  Check(store.files.size() == 3 && store.files.at(unpacked_disk) == kBytes && store.files.at(std::string(kOtherDisk)) == kBytes, kName,
        "while the disk in the folder the system's archive unpacks into and every other disk stay as they were");
  Check(store.folders == folders && store.folders.contains(unpacked), kName, "and no folder goes, the unpacked one included");
  Check(store.files.at(std::string(kSettings)) == kSettingsBytes, kName, "and the emulator's settings stay byte for byte, though they name the disk");
  Check(SameDrives(drives, store.slots) && store.boot_requests == boot_requests, kName, "and the drives are as they were, with no request to the emulator");
}

/// A copy in the folder of copies: `/disks/backups/nextstep-2.2-1.dd`.
constexpr std::string_view kCopy = "/disks/backups/nextstep-2.2-1.dd";
/// That copy's file name, as the route hands it over: `nextstep-2.2-1.dd`.
constexpr std::string_view kCopyName = "nextstep-2.2-1.dd";

void TestACopyGoesAndNothingElse() {
  MemoryDiskStore store;
  store.Put(kCopy, kBytes);
  store.Put(kFetchedDisk, kBytes);
  Check(RemoveBackupCopy(store, kCopyName) == DiskFileRemoval::kRemoved, kName, "a copy in the folder of copies is removed");
  Check(!store.files.contains(kCopy) && store.files.contains(kFetchedDisk), kName, "and only that copy is gone, the disk beside it stays");
  Check(RemoveBackupCopy(store, kCopyName) == DiskFileRemoval::kAbsent, kName, "a copy the folder does not hold has nothing to remove");
  Check(RemoveBackupCopy(store, "nextstep-2.2.dd") == DiskFileRemoval::kAbsent && store.files.contains(kFetchedDisk), kName,
        "a disk's own name names a copy in the folder of copies, so the disk outside it stays");
}

void TestACopyInADriveStays() {
  MemoryDiskStore store;
  store.Put(kCopy, kBytes);
  static_cast<void>(store.RequestBoot(kCopy));
  Check(RemoveBackupCopy(store, kCopyName) == DiskFileRemoval::kInADrive, kName, "a copy the NeXT boots is not removed");
  Check(store.files.contains(kCopy), kName, "and stays on the card");
}

}  // namespace

int main() {
  TestTheFetchedDiskGoes();
  TestNoDiskIsAbsent();
  TestADiskInADriveStays();
  TestOnlyTheNamedDiskGoes();
  TestACopyGoesAndNothingElse();
  TestACopyInADriveStays();
  return prvsly::test::Finish();
}
