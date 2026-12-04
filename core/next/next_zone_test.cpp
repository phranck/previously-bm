//
// next_zone_test.cpp
//
// Tests pointing NeXTSTEP's `localtime` at NeXTSTEP's own file of the Pi's
// zone (core/next/next_zone.hpp) in a small image built in memory, where
// `localtime` leads to the zone a person chose in NeXTSTEP's Preferences, by a
// hard link as on a fresh NeXTSTEP or a symbolic one as Preferences leaves it:
// with the switch off the image keeps that zone, with it on `localtime` leads
// to `GMT+1` while every zone file stays byte for byte as it was, a named file
// longer than a piece read at a time is found by its length and CRC-32, and an
// image without NeXTSTEP's file of the zone, with another zone in a file of
// that name, or without `localtime` is left alone.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/next/next_zone.hpp"

#include "core/next/memory_next_image.hpp"
#include "core/next/next_ufs.hpp"
#include "core/testing/check.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::next::FactsOf;
using prvsly::next::FindNextFile;
using prvsly::next::MemoryNextImage;
using prvsly::next::NextZoneChange;
using prvsly::next::PointNextName;
using prvsly::next::PutTestDirectory;
using prvsly::next::PutTestFastLink;
using prvsly::next::PutTestFile;
using prvsly::next::PutTestInode;
using prvsly::next::PutTestLabelAndSuperblock;
using prvsly::next::PutTestLinkCount;
using prvsly::next::SetNextZone;
using prvsly::next::TestFragmentPlace;
using prvsly::next::TestLinkCount;
using prvsly::next::ZoneFileFacts;
using prvsly::next::kNextZonePath;
using prvsly::next::kTestBlockBytes;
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
/// The inode of `CET`, the zone chosen in NeXTSTEP's Preferences.
constexpr std::uint32_t kCetInode = 6;
/// The inode of `/etc`, a symbolic link to `private/etc` as on NeXTSTEP.
constexpr std::uint32_t kEtcLinkInode = 7;
/// The inode of `localtime` where it is a symbolic link to `/etc/zoneinfo/CET`.
constexpr std::uint32_t kLocaltimeLinkInode = 8;
/// The inode of `GMT+1`, NeXTSTEP's own file of the zone an hour east.
constexpr std::uint32_t kGmtPlus1Inode = 9;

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
/// The fragment of `GMT+1`'s contents.
constexpr std::uint32_t kGmtPlus1Fragment = 48;

/// The bytes of `CET` in the test image: `600`, as long as a zone file with
/// daylight saving is.
constexpr std::size_t kCetBytes = 600;
/// The bytes of a zone file standing in for one `NextZoneFile()` makes: `59`,
/// `kNextZoneFileBytesMax`.
constexpr std::size_t kZoneBytes = 59;
/// The byte `CET`'s stand-in contents are made of.
constexpr char kCetFill = 'C';
/// The byte the Pi's stand-in zone is made of, which `GMT+1` holds.
constexpr char kZoneFill = '1';
/// The name of NeXTSTEP's file of the Pi's zone.
constexpr std::string_view kZoneName = "GMT+1";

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
 * @brief Makes an image with `/private/etc/zoneinfo/CET` and `GMT+1`, `/etc`
 *        linked to `private/etc`, and `localtime` leading to `CET`, as
 *        NeXTSTEP's Preferences link a chosen zone.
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
                   {{kZoneinfoInode, "."}, {kEtcInode, ".."}, {kCetInode, "CET"}, {kGmtPlus1Inode, "GMT+1"}, {LocaltimeInode(localtime), "localtime"}});
  PutTestFile(image, kCetInode, kCetFragment, std::string(kCetBytes, kCetFill));
  PutTestLinkCount(image, kCetInode, localtime == Localtime::kHardLink ? 2 : 1);
  PutTestFile(image, kGmtPlus1Inode, kGmtPlus1Fragment, std::string(kZoneBytes, kZoneFill));
  PutTestLinkCount(image, kGmtPlus1Inode, 1);
  PutTestFastLink(image, kLocaltimeLinkInode, "/etc/zoneinfo/CET");
}

/**
 * @brief The Pi's stand-in zone file, the bytes `GMT+1` holds.
 * @return Its bytes.
 */
std::vector<std::byte> PiZone() { return std::vector<std::byte>(kZoneBytes, static_cast<std::byte>(kZoneFill)); }

/**
 * @brief The facts of NeXTSTEP's file of the Pi's zone, `GMT+1`.
 * @return Its name, length and CRC-32.
 */
ZoneFileFacts PiFacts() {
  static const std::vector<std::byte> zone = PiZone();
  return FactsOf(kZoneName, zone);
}

/**
 * @brief The facts of `CET` as the test image holds it, longer than a piece
 *        `SetNextZone()` reads at a time.
 * @return Its name, length and CRC-32.
 */
ZoneFileFacts CetFacts() {
  static const std::vector<std::byte> zone(kCetBytes, static_cast<std::byte>(kCetFill));
  return FactsOf("CET", zone);
}

/**
 * @brief Whether every zone file's block is byte for byte as it was.
 * @param before The image's bytes before.
 * @param image The image now.
 * @return `true` if `CET`'s and `GMT+1`'s blocks are unchanged.
 */
bool ZoneFilesKept(const std::vector<std::byte> &before, MemoryNextImage &image) {
  return std::ranges::all_of(std::array{kCetFragment, kGmtPlus1Fragment}, [&](std::uint32_t fragment) {
    const auto place = static_cast<std::size_t>(TestFragmentPlace(fragment));
    return std::ranges::equal(std::span{before}.subspan(place, kTestBlockBytes), image.Bytes().subspan(place, kTestBlockBytes));
  });
}

/**
 * @brief Whether `localtime` leads to a zone file.
 * @param image The image.
 * @param fragment The zone file's fragment.
 * @return `true` if `FindNextFile()` finds `localtime` there.
 */
bool LeadsTo(MemoryNextImage &image, std::uint32_t fragment) {
  const auto file = FindNextFile(image, kNextZonePath);
  return file.has_value() && file->offset == TestFragmentPlace(fragment);
}

/**
 * @brief The image's bytes.
 * @param image The image.
 * @return A copy of them.
 */
std::vector<std::byte> Copy(MemoryNextImage &image) { return {image.Bytes().begin(), image.Bytes().end()}; }

void TestSwitchOff() {
  for (const Localtime localtime : {Localtime::kHardLink, Localtime::kSymbolicLink}) {
    MemoryNextImage image;
    PutZoneinfo(image, localtime);
    const std::vector<std::byte> before = Copy(image);
    Check(SetNextZone(image, false, PiFacts()) == NextZoneChange::kLeftToNextstep, kName, "with the switch off, NeXTSTEP keeps its own zone");
    Check(std::ranges::equal(before, image.Bytes()), kName, "and the image stays byte for byte as it was");
  }
}

void TestSwitchOnSymbolicLink() {
  MemoryNextImage image;
  PutZoneinfo(image, Localtime::kSymbolicLink);
  const std::vector<std::byte> before = Copy(image);
  Check(SetNextZone(image, true, PiFacts()) == NextZoneChange::kSet, kName,
        "with the switch on, a localtime that Preferences left as a symbolic link is set");
  Check(LeadsTo(image, kGmtPlus1Fragment), kName, "and leads to NeXTSTEP's own GMT+1");
  Check(ZoneFilesKept(before, image), kName, "while CET, the zone chosen in Preferences, and GMT+1 stay byte for byte as they were");
  Check(PointNextName(image, kNextZonePath, "/etc/zoneinfo/CET") && LeadsTo(image, kCetFragment) && ZoneFilesKept(before, image), kName,
        "and choosing CET again leads to CET as it was");
}

void TestSwitchOnHardLink() {
  MemoryNextImage image;
  PutZoneinfo(image, Localtime::kHardLink);
  const std::vector<std::byte> before = Copy(image);
  Check(SetNextZone(image, true, PiFacts()) == NextZoneChange::kSet, kName, "with the switch on, a localtime that is a hard link is set");
  Check(LeadsTo(image, kGmtPlus1Fragment), kName, "and leads to NeXTSTEP's own GMT+1");
  Check(ZoneFilesKept(before, image), kName, "while CET and GMT+1 stay byte for byte as they were");
  Check(TestLinkCount(image, kCetInode) == 1 && TestLinkCount(image, kGmtPlus1Inode) == 2, kName,
        "CET is named once less and GMT+1 once more, as fsck counts them");
  Check(SetNextZone(image, true, PiFacts()) == NextZoneChange::kSet && TestLinkCount(image, kGmtPlus1Inode) == 2, kName,
        "a second start finds it set and counts nothing twice");
}

void TestNamedFile() {
  MemoryNextImage image;
  PutZoneinfo(image, Localtime::kHardLink);
  const std::vector<std::byte> before = Copy(image);
  Check(SetNextZone(image, true, PiFacts()) == NextZoneChange::kSet && LeadsTo(image, kGmtPlus1Fragment), kName, "GMT+1 first");
  ZoneFileFacts changed = CetFacts();
  changed.crc ^= 1U;
  Check(SetNextZone(image, true, changed) == NextZoneChange::kNoZoneFile && LeadsTo(image, kGmtPlus1Fragment), kName,
        "a named file whose CRC-32 is not NeXTSTEP's is refused, and localtime stays");
  changed = CetFacts();
  changed.bytes -= 1;
  Check(SetNextZone(image, true, changed) == NextZoneChange::kNoZoneFile, kName, "so is one of another length");
  Check(SetNextZone(image, true, CetFacts()) == NextZoneChange::kSet && LeadsTo(image, kCetFragment), kName,
        "CET, read in two pieces, leads localtime back to CET");
  Check(ZoneFilesKept(before, image) && TestLinkCount(image, kCetInode) == 2 && TestLinkCount(image, kGmtPlus1Inode) == 1, kName,
        "with every zone file as it was and the counts as before");
}

void TestNotSet() {
  MemoryNextImage no_file;
  PutZoneinfo(no_file, Localtime::kSymbolicLink);
  std::vector<std::byte> before = Copy(no_file);
  Check(SetNextZone(no_file, true, {.name = "GMT+14", .bytes = PiFacts().bytes, .crc = PiFacts().crc}) == NextZoneChange::kNoZoneFile && std::ranges::equal(before, no_file.Bytes()), kName,
        "a zone NeXTSTEP has no file for leaves the image alone");
  Check(SetNextZone(no_file, true, {.name = "", .bytes = PiFacts().bytes, .crc = PiFacts().crc}) == NextZoneChange::kNoZoneFile && std::ranges::equal(before, no_file.Bytes()), kName,
        "so does a zone with no name, one with minutes past the hour");
  std::vector<std::byte> other = PiZone();
  other.back() = std::byte{0};
  Check(SetNextZone(no_file, true, FactsOf(kZoneName, other)) == NextZoneChange::kNoZoneFile && std::ranges::equal(before, no_file.Bytes()), kName,
        "and a file of the zone's name that holds another zone");
  MemoryNextImage no_localtime;
  PutZoneinfo(no_localtime, Localtime::kMissing);
  before = Copy(no_localtime);
  Check(SetNextZone(no_localtime, true, PiFacts()) == NextZoneChange::kNotSet && std::ranges::equal(before, no_localtime.Bytes()), kName,
        "an image without localtime is left alone");
}

}  // namespace

int main() {
  TestSwitchOff();
  TestSwitchOnSymbolicLink();
  TestSwitchOnHardLink();
  TestNamedFile();
  TestNotSet();
  return prvsly::test::Finish();
}
