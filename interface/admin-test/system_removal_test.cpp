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
#include "interface/admin-disks/known_systems.hpp"
#include "interface/admin-disks/memory_disk_store.hpp"
#include "interface/admin-test/system_removal.hpp"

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
  TestACopyGoesAndNothingElse();
  TestACopyInADriveStays();
  return prvsly::test::Finish();
}
