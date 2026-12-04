//
// next_zone_test.cpp
//
// Tests writing a time zone into NeXTSTEP's `localtime` (core/next/next_zone.hpp)
// in a small image built in memory: a `localtime` that is still the image's
// own file, `US/Pacific`, takes the zone, again at the next start; one that a
// zone chosen in NeXTSTEP's Preferences links to another file keeps it; and an
// image without `US/Pacific`, or whose `localtime` is too short, is left alone.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/next/next_zone.hpp"

#include "core/next/memory_next_image.hpp"
#include "core/testing/check.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::next::MemoryNextImage;
using prvsly::next::NextZoneWrite;
using prvsly::next::PutTestDirectory;
using prvsly::next::PutTestFile;
using prvsly::next::PutTestInode;
using prvsly::next::PutTestLabelAndSuperblock;
using prvsly::next::TestFragmentPlace;
using prvsly::next::WriteNextZone;
using prvsly::next::kTestDirectoryBytes;
using prvsly::next::kTestDirectoryMode;
using prvsly::next::kTestRootInode;
using prvsly::test::Check;

/// The test's name in its report.
constexpr const char *kName = "next zone";

/// The inode of `/private`.
constexpr std::uint32_t kPrivateInode = 3;
/// The inode of `/private/etc`.
constexpr std::uint32_t kEtcInode = 4;
/// The inode of `/private/etc/zoneinfo`.
constexpr std::uint32_t kZoneinfoInode = 5;
/// The inode of `/private/etc/zoneinfo/US`.
constexpr std::uint32_t kUsInode = 6;
/// The inode of `US/Pacific`, which a fresh image's `localtime` shares.
constexpr std::uint32_t kPacificInode = 7;
/// The inode of `CET`, a zone a person may choose in NeXTSTEP.
constexpr std::uint32_t kCetInode = 8;

/// The fragment of the root directory's block.
constexpr std::uint32_t kRootFragment = 32;
/// The fragment of `/private`'s block.
constexpr std::uint32_t kPrivateFragment = 33;
/// The fragment of `/private/etc`'s block.
constexpr std::uint32_t kEtcFragment = 34;
/// The fragment of `/private/etc/zoneinfo`'s block.
constexpr std::uint32_t kZoneinfoFragment = 35;
/// The fragment of `/private/etc/zoneinfo/US`'s block.
constexpr std::uint32_t kUsFragment = 36;
/// The fragment of `US/Pacific`'s contents.
constexpr std::uint32_t kPacificFragment = 40;
/// The fragment of `CET`'s contents.
constexpr std::uint32_t kCetFragment = 48;

/// What `US/Pacific` holds before a write: a stand-in of NeXTSTEP's own file,
/// longer than any zone `NextZoneFile()` makes, as NeXTSTEP's own is.
const std::string kPacificContents(814, 'P');
/// What `CET` holds: a stand-in of NeXTSTEP's own file.
const std::string kCetContents(600, 'C');

/**
 * @brief A zone file's bytes, standing in for one `NextZoneFile()` makes.
 * @param fill The byte it is made of, to tell two zones apart.
 * @return `59` bytes of @p fill.
 */
std::vector<std::byte> Zone(std::byte fill) { return std::vector<std::byte>(59, fill); }

/**
 * @brief Makes an image with `/private/etc/zoneinfo`, `US/Pacific` and `CET`.
 * @param image The image, blank.
 * @param localtime The inode `localtime` goes by: `kPacificInode` for a fresh
 *        NeXTSTEP, `kCetInode` after CET was chosen in its Preferences, or `0`
 *        for none.
 * @param with_pacific Whether `US/Pacific` is in the `US` directory.
 */
void PutZoneinfo(MemoryNextImage &image, std::uint32_t localtime, bool with_pacific) {
  PutTestLabelAndSuperblock(image);
  PutTestInode(image, kTestRootInode, kTestDirectoryMode, kTestDirectoryBytes, kRootFragment);
  PutTestDirectory(image, kRootFragment, {{kTestRootInode, "."}, {kTestRootInode, ".."}, {kPrivateInode, "private"}});
  PutTestInode(image, kPrivateInode, kTestDirectoryMode, kTestDirectoryBytes, kPrivateFragment);
  PutTestDirectory(image, kPrivateFragment, {{kPrivateInode, "."}, {kTestRootInode, ".."}, {kEtcInode, "etc"}});
  PutTestInode(image, kEtcInode, kTestDirectoryMode, kTestDirectoryBytes, kEtcFragment);
  PutTestDirectory(image, kEtcFragment, {{kEtcInode, "."}, {kPrivateInode, ".."}, {kZoneinfoInode, "zoneinfo"}});
  PutTestInode(image, kZoneinfoInode, kTestDirectoryMode, kTestDirectoryBytes, kZoneinfoFragment);
  PutTestDirectory(image, kZoneinfoFragment,
                   {{kZoneinfoInode, "."}, {kEtcInode, ".."}, {kUsInode, "US"}, {kCetInode, "CET"}, {localtime, "localtime"}});
  PutTestInode(image, kUsInode, kTestDirectoryMode, kTestDirectoryBytes, kUsFragment);
  PutTestDirectory(image, kUsFragment, {{kUsInode, "."}, {kZoneinfoInode, ".."}, {with_pacific ? kPacificInode : 0, "Pacific"}});
  PutTestFile(image, kPacificInode, kPacificFragment, kPacificContents);
  PutTestFile(image, kCetInode, kCetFragment, kCetContents);
}

/**
 * @brief Whether a file's first bytes in the image are a text's.
 * @param image The image.
 * @param fragment Where the file's contents start.
 * @param contents The text.
 * @return `true` if they are.
 */
bool Holds(MemoryNextImage &image, std::uint32_t fragment, std::string_view contents) {
  const std::span<const std::byte> bytes = image.Bytes().subspan(TestFragmentPlace(fragment), contents.size());
  return std::ranges::equal(bytes, contents, [](std::byte byte, char character) { return byte == static_cast<std::byte>(character); });
}

/**
 * @brief Whether a file's first bytes in the image are a zone's, and the rest
 *        are as a text has them.
 * @param image The image.
 * @param fragment Where the file's contents start.
 * @param zone The zone's bytes.
 * @param contents What the file held before.
 * @return `true` if they are.
 */
bool HoldsZone(MemoryNextImage &image, std::uint32_t fragment, std::span<const std::byte> zone, std::string_view contents) {
  const std::span<const std::byte> bytes = image.Bytes().subspan(TestFragmentPlace(fragment), contents.size());
  return std::ranges::equal(bytes.first(zone.size()), zone) &&
         std::ranges::equal(bytes.subspan(zone.size()), contents.substr(zone.size()),
                            [](std::byte byte, char character) { return byte == static_cast<std::byte>(character); });
}

void TestImageOwnZone() {
  MemoryNextImage image;
  PutZoneinfo(image, kPacificInode, true);
  const std::vector<std::byte> first = Zone(std::byte{0x11});
  Check(WriteNextZone(image, first) == NextZoneWrite::kWritten, kName, "a localtime that is still US/Pacific takes the Pi's zone");
  Check(HoldsZone(image, kPacificFragment, first, kPacificContents), kName, "the zone is at the file's start, and the bytes after it stay");
  const std::vector<std::byte> second = Zone(std::byte{0x22});
  Check(WriteNextZone(image, second) == NextZoneWrite::kWritten && HoldsZone(image, kPacificFragment, second, kPacificContents), kName,
        "at the next start, a localtime the Pi wrote takes the Pi's zone again");
  Check(Holds(image, kCetFragment, kCetContents), kName, "no other zone file changes");
}

void TestZoneChosenInNextstep() {
  MemoryNextImage image;
  PutZoneinfo(image, kCetInode, true);
  Check(WriteNextZone(image, Zone(std::byte{0x11})) == NextZoneWrite::kChosenInNextstep, kName,
        "a localtime that Preferences linked to CET is a zone chosen in NeXTSTEP");
  Check(Holds(image, kCetFragment, kCetContents) && Holds(image, kPacificFragment, kPacificContents), kName,
        "and the zone chosen in NeXTSTEP stays, as does US/Pacific");
}

void TestNotWritten() {
  MemoryNextImage no_pacific;
  PutZoneinfo(no_pacific, kPacificInode, false);
  Check(WriteNextZone(no_pacific, Zone(std::byte{0x11})) == NextZoneWrite::kNotWritten && Holds(no_pacific, kPacificFragment, kPacificContents),
        kName, "an image without US/Pacific is left alone");
  MemoryNextImage no_localtime;
  PutZoneinfo(no_localtime, 0, true);
  Check(WriteNextZone(no_localtime, Zone(std::byte{0x11})) == NextZoneWrite::kNotWritten && Holds(no_localtime, kPacificFragment, kPacificContents),
        kName, "an image without localtime is left alone");
  MemoryNextImage short_file;
  PutZoneinfo(short_file, kPacificInode, true);
  const std::vector<std::byte> longer(kPacificContents.size() + 1, std::byte{0x11});
  Check(WriteNextZone(short_file, longer) == NextZoneWrite::kNotWritten && Holds(short_file, kPacificFragment, kPacificContents), kName,
        "a zone longer than localtime is not written");
}

}  // namespace

int main() {
  TestImageOwnZone();
  TestZoneChosenInNextstep();
  TestNotWritten();
  return prvsly::test::Finish();
}
