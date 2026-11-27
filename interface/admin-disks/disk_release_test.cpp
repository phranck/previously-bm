/**
 * @file disk_release_test.cpp
 * @brief Tests which known system a disk image holds (`disk_release.hpp`): the image is only read, and a release file that cannot be read names no system.
 *
 * The card is `MemoryDiskStore`, and the disks are `NextDiskHolding()`'s.
 * Which system a disk under any name boots is tested through the routes in
 * `disk_routes_test.cpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/next/memory_next_image.hpp"
#include "core/testing/check.hpp"
#include "interface/admin-disks/disk_release.hpp"
#include "interface/admin-disks/memory_disk_store.hpp"
#include "interface/admin-disks/release_test_disk.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::CardImage;
using prvsly::admin::MemoryDiskStore;
using prvsly::admin::NextDiskHolding;
using prvsly::admin::SystemOnDisk;
using prvsly::admin::kTestVersion33;
using prvsly::admin::kTestVersionFragment;
using prvsly::next::TestFragmentPlace;
using prvsly::test::Check;

constexpr const char *kName = "disk release";
/// The disk the tests put on the card: `/disks/nextstep-3.3.img`.
constexpr std::string_view kDisk = "/disks/nextstep-3.3.img";
/// The bytes a test reads or tries to write: `4`.
constexpr std::size_t kProbeBytes = 4;

void TestTheImageIsOnlyRead() {
  MemoryDiskStore store;
  const std::string disk = NextDiskHolding(kTestVersion33);
  store.Put(kDisk, disk);
  CardImage image(store, kDisk);
  std::array<std::byte, kProbeBytes> label{};
  Check(image.Read(0, label) && label.at(0) == std::byte{'d'}, kName, "the image is read from the card");
  const std::array<std::byte, kProbeBytes> zeros{};
  Check(!image.Write(0, zeros) && store.files.at(std::string(kDisk)) == disk, kName, "and every write is refused, the image left as it is");
}

void TestAReleaseFileCutShortNamesNoSystem() {
  MemoryDiskStore store;
  const std::string whole = NextDiskHolding(kTestVersion33);
  store.Put(kDisk, whole);
  Check(SystemOnDisk(store, kDisk) != nullptr, kName, "a whole disk names its system");
  store.Put(kDisk, std::string_view(whole).substr(0, TestFragmentPlace(kTestVersionFragment) + 1));
  Check(SystemOnDisk(store, kDisk) == nullptr, kName, "a disk that ends inside its release file names none");
}

}  // namespace

int main() {
  TestTheImageIsOnlyRead();
  TestAReleaseFileCutShortNamesNoSystem();
  return prvsly::test::Finish();
}
