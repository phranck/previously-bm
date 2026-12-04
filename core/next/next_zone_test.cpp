//
// next_zone_test.cpp
//
// Tests writing a time zone into NeXTSTEP's `localtime` (core/next/next_zone.hpp)
// in a small image built in memory, where `localtime` is linked to the zone a
// person chose in NeXTSTEP's Preferences, by a hard link as on a fresh
// NeXTSTEP or a symbolic one as Preferences leaves it: with the switch off the
// image keeps that zone, with it on the zone goes over it, and an image
// without `localtime`, or whose `localtime` is too short, is left alone.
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
using prvsly::next::PutTestFastLink;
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
/// The inode of `CET`, the zone chosen in NeXTSTEP's Preferences, which
/// `localtime` is linked to.
constexpr std::uint32_t kCetInode = 6;
/// The inode of `/etc`, a symbolic link to `private/etc` as on NeXTSTEP.
constexpr std::uint32_t kEtcLinkInode = 7;
/// The inode of `localtime` where it is a symbolic link to `/etc/zoneinfo/CET`.
constexpr std::uint32_t kLocaltimeLinkInode = 8;

/// The fragment of the root directory's block.
constexpr std::uint32_t kRootFragment = 32;
/// The fragment of `/private`'s block.
constexpr std::uint32_t kPrivateFragment = 33;
/// The fragment of `/private/etc`'s block.
constexpr std::uint32_t kEtcFragment = 34;
/// The fragment of `/private/etc/zoneinfo`'s block.
constexpr std::uint32_t kZoneinfoFragment = 35;
/// The fragment of `CET`'s contents.
constexpr std::uint32_t kCetFragment = 40;

/// The bytes of `CET` in the test image: `600`, longer than any zone
/// `NextZoneFile()` makes, as NeXTSTEP's own zone files are.
constexpr std::size_t kCetBytes = 600;
/// The bytes of a zone file standing in for one `NextZoneFile()` makes: `59`,
/// `kNextZoneFileBytesMax`.
constexpr std::size_t kZoneBytes = 59;
/// The byte `CET`'s stand-in contents are made of.
constexpr char kCetFill = 'C';
/// The byte the Pi's stand-in zone is made of.
constexpr std::byte kZoneFill{0x11};

/** @brief How `localtime` is in the test image. */
enum class Localtime {
  kHardLink,      ///< A hard link to `CET`, as on a fresh NeXTSTEP.
  kSymbolicLink,  ///< A symbolic link to `/etc/zoneinfo/CET`, as NeXTSTEP's Preferences leave it.
  kMissing,       ///< Not there.
};

/**
 * @brief The inode the directory entry `localtime` goes by.
 * @param localtime How `localtime` is.
 * @return `CET`'s inode, the link's, or `0` for a deleted entry.
 */
std::uint32_t LocaltimeInode(Localtime localtime) {
  switch (localtime) {
    case Localtime::kHardLink:
      return kCetInode;
    case Localtime::kSymbolicLink:
      return kLocaltimeLinkInode;
    case Localtime::kMissing:
      break;
  }
  return 0;
}

/**
 * @brief Makes an image with `/private/etc/zoneinfo/CET`, `/etc` linked to
 *        `private/etc`, and `localtime` linked to `CET`, as NeXTSTEP's
 *        Preferences link a chosen zone.
 * @param image The image, blank.
 * @param localtime How `localtime` is.
 */
void PutZoneinfo(MemoryNextImage &image, Localtime localtime) {
  PutTestLabelAndSuperblock(image);
  PutTestInode(image, kTestRootInode, kTestDirectoryMode, kTestDirectoryBytes, kRootFragment);
  PutTestDirectory(image, kRootFragment, {{kTestRootInode, "."}, {kTestRootInode, ".."}, {kPrivateInode, "private"}, {kEtcLinkInode, "etc"}});
  PutTestFastLink(image, kEtcLinkInode, "private/etc");
  PutTestInode(image, kPrivateInode, kTestDirectoryMode, kTestDirectoryBytes, kPrivateFragment);
  PutTestDirectory(image, kPrivateFragment, {{kPrivateInode, "."}, {kTestRootInode, ".."}, {kEtcInode, "etc"}});
  PutTestInode(image, kEtcInode, kTestDirectoryMode, kTestDirectoryBytes, kEtcFragment);
  PutTestDirectory(image, kEtcFragment, {{kEtcInode, "."}, {kPrivateInode, ".."}, {kZoneinfoInode, "zoneinfo"}});
  PutTestInode(image, kZoneinfoInode, kTestDirectoryMode, kTestDirectoryBytes, kZoneinfoFragment);
  PutTestDirectory(image, kZoneinfoFragment,
                   {{kZoneinfoInode, "."}, {kEtcInode, ".."}, {kCetInode, "CET"}, {LocaltimeInode(localtime), "localtime"}});
  PutTestFile(image, kCetInode, kCetFragment, std::string(kCetBytes, kCetFill));
  PutTestFastLink(image, kLocaltimeLinkInode, "/etc/zoneinfo/CET");
}

/**
 * @brief Whether `CET` still holds what NeXTSTEP's Preferences put there.
 * @param image The image.
 * @return `true` if every one of its bytes is `kCetFill`.
 */
bool KeepsChosenZone(MemoryNextImage &image) {
  return std::ranges::all_of(image.Bytes().subspan(TestFragmentPlace(kCetFragment), kCetBytes),
                             [](std::byte byte) { return byte == static_cast<std::byte>(kCetFill); });
}

/**
 * @brief Whether `localtime` starts with a zone, its other bytes as they were.
 * @param image The image.
 * @param zone The zone's bytes.
 * @return `true` if it does.
 */
bool HoldsZone(MemoryNextImage &image, std::span<const std::byte> zone) {
  const std::span<const std::byte> bytes = image.Bytes().subspan(TestFragmentPlace(kCetFragment), kCetBytes);
  return std::ranges::equal(bytes.first(zone.size()), zone) &&
         std::ranges::all_of(bytes.subspan(zone.size()), [](std::byte byte) { return byte == static_cast<std::byte>(kCetFill); });
}

void TestSwitchOff() {
  for (const Localtime localtime : {Localtime::kHardLink, Localtime::kSymbolicLink}) {
    MemoryNextImage image;
    PutZoneinfo(image, localtime);
    const std::vector<std::byte> zone(kZoneBytes, kZoneFill);
    Check(WriteNextZone(image, false, zone) == NextZoneWrite::kLeftToNextstep, kName, "with the switch off, NeXTSTEP keeps its own zone");
    Check(KeepsChosenZone(image), kName, "and the zone chosen in NeXTSTEP's Preferences stays as it was");
  }
}

void TestSwitchOn() {
  MemoryNextImage image;
  PutZoneinfo(image, Localtime::kHardLink);
  const std::vector<std::byte> zone(kZoneBytes, kZoneFill);
  Check(WriteNextZone(image, true, zone) == NextZoneWrite::kWritten, kName, "with the switch on, localtime takes the Pi's zone");
  Check(HoldsZone(image, zone), kName, "over the zone chosen in NeXTSTEP, at the file's start, the bytes after it as they were");
  MemoryNextImage linked;
  PutZoneinfo(linked, Localtime::kSymbolicLink);
  Check(WriteNextZone(linked, true, zone) == NextZoneWrite::kWritten && HoldsZone(linked, zone), kName,
        "a localtime that Preferences left as a symbolic link takes the Pi's zone too, in the zone file it points to");
}

void TestNotWritten() {
  const std::vector<std::byte> zone(kZoneBytes, kZoneFill);
  MemoryNextImage no_localtime;
  PutZoneinfo(no_localtime, Localtime::kMissing);
  Check(WriteNextZone(no_localtime, true, zone) == NextZoneWrite::kNotWritten && KeepsChosenZone(no_localtime), kName,
        "an image without localtime is left alone");
  MemoryNextImage short_file;
  PutZoneinfo(short_file, Localtime::kHardLink);
  const std::vector<std::byte> longer(kCetBytes + 1, kZoneFill);
  Check(WriteNextZone(short_file, true, longer) == NextZoneWrite::kNotWritten && KeepsChosenZone(short_file), kName,
        "a zone longer than localtime is not written");
}

}  // namespace

int main() {
  TestSwitchOff();
  TestSwitchOn();
  TestNotWritten();
  return prvsly::test::Finish();
}
