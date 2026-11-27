/**
 * @file test_disk_test.cpp
 * @brief Tests the test disk (`test_disk.hpp`): it takes the system's own name whole, and a card that has a disk of the system, or runs out of room, keeps what it had.
 *
 * The card is `MemoryDiskStore`. The route that asks for the disk is tested in
 * `test_routes_test.cpp` with a machine that only records what it was asked.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/next/next_folder.hpp"
#include "core/testing/check.hpp"
#include "interface/admin-disks/card_layout.hpp"
#include "interface/admin-disks/known_systems.hpp"
#include "interface/admin-disks/memory_disk_store.hpp"
#include "interface/admin-test/test_disk.hpp"

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::KnownSystem;
using prvsly::admin::MakeTestDisk;
using prvsly::admin::MemoryDiskStore;
using prvsly::admin::TestDiskMaking;
using prvsly::admin::kTestDiskBytes;
using prvsly::test::Check;

constexpr const char *kName = "test disk";
/// The system the tests make a disk for: `kKnownSystems`' first, NeXTSTEP 2.2.
const KnownSystem &kSystem = prvsly::admin::kKnownSystems.front();
/// The system's own name, which the disk takes: `/disks/nextstep-2.2.dd`.
constexpr std::string_view kNamedDisk = "/disks/nextstep-2.2.dd";
/// Where the disk is written until it is whole: `/disks/nextstep-2.2.dd.new`.
constexpr std::string_view kUnfinishedDisk = "/disks/nextstep-2.2.dd.new";
/// What the owner's disk holds in these tests: `"owner"`.
constexpr std::string_view kOwnerBytes = "owner";
/// The bytes after which the card is full, in the test of a card without room: `1` MiB, well below `kTestDiskBytes`.
constexpr std::uint64_t kRoomBytes = std::uint64_t{1024} * 1024;

/**
 * @brief Gives a card the folder of the disks, where the test disk goes.
 * @param store The card, which has no folder but the root at first.
 */
void AddDisksFolder(MemoryDiskStore &store) { store.folders.emplace(prvsly::admin::kDisksPath); }

void TestTheDiskTakesTheSystemsName() {
  MemoryDiskStore store;
  AddDisksFolder(store);
  prvsly::next::CardFolder scratch;
  Check(MakeTestDisk(store, kSystem, scratch) == TestDiskMaking::kMade, kName, "a card without the system gets the disk");
  const auto found = store.files.find(kNamedDisk);
  Check(found != store.files.end() && found->second.size() == kTestDiskBytes, kName, "under the system's own name, kTestDiskBytes long");
  Check(found != store.files.end() && std::ranges::all_of(found->second, [](char byte) { return byte == 0; }), kName, "and all zeros");
  Check(!store.files.contains(kUnfinishedDisk) && store.files.size() == 1, kName, "and nothing else is left on the card");
}

void TestAFileUnderTheNameStays() {
  MemoryDiskStore store;
  AddDisksFolder(store);
  store.Put(kNamedDisk, kOwnerBytes);
  prvsly::next::CardFolder scratch;
  Check(MakeTestDisk(store, kSystem, scratch) == TestDiskMaking::kPresent, kName, "a card with a disk under the system's name is refused");
  Check(store.files.at(std::string(kNamedDisk)) == kOwnerBytes && store.files.size() == 1, kName, "and the disk is as it was");
}

void TestAnUnpackedFolderStays() {
  MemoryDiskStore store;
  AddDisksFolder(store);
  const std::string owner_disk = std::string(prvsly::admin::kDisksPath) + "/" + std::string(prvsly::admin::UnpackedFolderName(kSystem)) + "/disk.dd";
  store.Put(owner_disk, kOwnerBytes);
  prvsly::next::CardFolder scratch;
  Check(MakeTestDisk(store, kSystem, scratch) == TestDiskMaking::kPresent, kName, "a card with the folder the system's archive unpacks into is refused");
  Check(!store.files.contains(kNamedDisk) && store.files.size() == 1, kName, "and gets no disk beside the one in that folder");
}

void TestAFullCardKeepsNothing() {
  MemoryDiskStore store;
  AddDisksFolder(store);
  store.write_fails_after = kRoomBytes;
  prvsly::next::CardFolder scratch;
  Check(MakeTestDisk(store, kSystem, scratch) == TestDiskMaking::kFailed, kName, "a card that runs out of room fails the disk");
  Check(store.files.empty(), kName, "and keeps neither the disk nor the part of it that was written");
}

/**
 * @brief A system whose name makes a path longer than a `TextLine` holds gets no disk, and the card is left as it was.
 */
void TestANameTooLongForAPathFails() {
  // `/disks/` and `.dd` take 10 characters, so 250 make a name no `TextLine` holds.
  constexpr std::size_t kNameTooLong = 250;
  // 243 make a name that fits, but not with `.new` after it.
  constexpr std::size_t kNameWithoutRoomForNew = 243;
  for (const std::size_t length : {kNameTooLong, kNameWithoutRoomForNew}) {
    const std::string identifier(length, 'n');
    const KnownSystem system{.identifier = identifier, .name = "Long", .archive = "Long.7z"};
    MemoryDiskStore store;
    AddDisksFolder(store);
    prvsly::next::CardFolder scratch;
    Check(MakeTestDisk(store, system, scratch) == TestDiskMaking::kFailed && store.files.empty(), kName, "a name too long for the disk's path or its unfinished file's fails and writes nothing");
  }
}

}  // namespace

int main() {
  TestTheDiskTakesTheSystemsName();
  TestAFileUnderTheNameStays();
  TestAnUnpackedFolderStays();
  TestAFullCardKeepsNothing();
  TestANameTooLongForAPathFails();
  return prvsly::test::Finish();
}
