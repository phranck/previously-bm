//
// next_ufs_test.cpp
//
// Tests finding a file in the UFS of a NeXT disk image (core/next/next_ufs.hpp)
// in a small image built in memory: a file by its path, in the first and in a
// later cylinder group, names that are not there, what is not a directory or
// a regular file, a file that is empty or larger than a block, a deleted
// entry of the same name, symbolic links on the way and at the end (with the
// target in the inode or in a block, absolute or relative, a loop, a link to
// nothing), a name pointed at another file through a fast link or a hard
// link with the files' contents and counts checked, and images with no label, a label with no root partition, no UFS,
// or that end too soon.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/next/next_ufs.hpp"

#include "core/memory/big_endian.hpp"
#include "core/next/memory_next_image.hpp"
#include "core/testing/check.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using prvsly::StoreBigEndian;
using prvsly::next::FindNextFile;
using prvsly::next::PointNextName;
using prvsly::next::PutTestLinkCount;
using prvsly::next::TestLinkCount;
using prvsly::next::MemoryNextImage;
using prvsly::next::PutTestBlockLink;
using prvsly::next::PutTestDirectory;
using prvsly::next::PutTestFastLink;
using prvsly::next::PutTestInode;
using prvsly::next::PutTestLabelAndSuperblock;
using prvsly::next::TestFragmentPlace;
using prvsly::next::kTestBlockBytes;
using prvsly::next::kTestDirectoryBytes;
using prvsly::next::kTestDirectoryMode;
using prvsly::next::kTestFileMode;
using prvsly::next::kTestFragmentsPerGroup;
using prvsly::next::kTestInodesPerGroup;
using prvsly::next::kTestLabelRootPlace;
using prvsly::next::kTestPartitionStart;
using prvsly::next::kTestRootInode;
using prvsly::next::kTestSuperblockBlockBytesPlace;
using prvsly::next::kTestSuperblockBytes;
using prvsly::next::kTestSuperblockMagicPlace;
using prvsly::next::kTestSuperblockPlace;
using prvsly::test::Check;

constexpr const char *kName = "next ufs";

/// The inodes of the test image's files and directories.
constexpr std::uint32_t kPrivateInode = 3;
constexpr std::uint32_t kEtcInode = 4;
constexpr std::uint32_t kLocaltimeInode = 5;
constexpr std::uint32_t kBigInode = 6;
constexpr std::uint32_t kEmptyInode = 7;
/// The symbolic links: `/etc` to `private/etc`, and in it `zone` to
/// `/etc/localtime`, `block` to `localtime` with the target in a block, `up` to
/// `../etc/localtime`, `loop` to itself, and `nowhere` to `missing`.
constexpr std::uint32_t kEtcLinkInode = 8;
constexpr std::uint32_t kZoneLinkInode = 9;
constexpr std::uint32_t kBlockLinkInode = 10;
constexpr std::uint32_t kUpLinkInode = 11;
constexpr std::uint32_t kLoopLinkInode = 12;
constexpr std::uint32_t kNowhereLinkInode = 13;
/// An inode in the second cylinder group.
constexpr std::uint32_t kLaterGroupInode = kTestInodesPerGroup + 8;

/// The fragments the contents lie in: the first group's, and the second's.
constexpr std::uint32_t kRootFragment = 32;
constexpr std::uint32_t kPrivateFragment = 33;
constexpr std::uint32_t kEtcFragment = 34;
constexpr std::uint32_t kLocaltimeFragment = 40;
constexpr std::uint32_t kBlockLinkFragment = 48;
constexpr std::uint32_t kLaterGroupFragment = kTestFragmentsPerGroup + 40;
constexpr std::uint32_t kLocaltimeBytes = 100;
constexpr std::uint32_t kBigBytes = kTestBlockBytes + 1;
/// A byte the contents of `localtime` are filled with.
constexpr std::byte kFill{0x5A};

/**
 * @brief The place `localtime`'s bytes are at.
 * @return Their offset in the test image.
 */
std::uint64_t LocaltimeOffset() { return TestFragmentPlace(kLocaltimeFragment); }

/**
 * @brief Makes the label, the superblock and the test's tree.
 * @param image The image, blank.
 */
void PutFileSystem(MemoryNextImage &image) {
  PutTestLabelAndSuperblock(image);
  // /private/etc/localtime, /private/etc/big, /private/etc/empty, and
  // /private/etc/later in the second group, beside a deleted `localtime`.
  PutTestInode(image, kTestRootInode, kTestDirectoryMode, kTestDirectoryBytes, kRootFragment);
  PutTestDirectory(image, kRootFragment, {{kTestRootInode, "."}, {kTestRootInode, ".."}, {kPrivateInode, "private"}, {kEtcLinkInode, "etc"}});
  PutTestInode(image, kPrivateInode, kTestDirectoryMode, kTestDirectoryBytes, kPrivateFragment);
  PutTestDirectory(image, kPrivateFragment, {{kPrivateInode, "."}, {kTestRootInode, ".."}, {kEtcInode, "etc"}});
  PutTestInode(image, kEtcInode, kTestDirectoryMode, kTestDirectoryBytes, kEtcFragment);
  PutTestDirectory(image, kEtcFragment,
                   {{kEtcInode, "."},
                    {kPrivateInode, ".."},
                    {0, "localtime"},
                    {kLocaltimeInode, "localtime"},
                    {kBigInode, "big"},
                    {kEmptyInode, "empty"},
                    {kLaterGroupInode, "later"},
                    {kZoneLinkInode, "zone"},
                    {kBlockLinkInode, "block"},
                    {kUpLinkInode, "up"},
                    {kLoopLinkInode, "loop"},
                    {kNowhereLinkInode, "nowhere"},
                    {kLocaltimeInode, "localtime.x"}});
  PutTestFastLink(image, kEtcLinkInode, "private/etc");
  PutTestFastLink(image, kZoneLinkInode, "/etc/localtime");
  PutTestBlockLink(image, kBlockLinkInode, kBlockLinkFragment, "localtime");
  PutTestFastLink(image, kUpLinkInode, "../etc/localtime");
  PutTestFastLink(image, kLoopLinkInode, "loop");
  PutTestFastLink(image, kNowhereLinkInode, "missing");
  PutTestInode(image, kLocaltimeInode, kTestFileMode, kLocaltimeBytes, kLocaltimeFragment);
  PutTestInode(image, kBigInode, kTestFileMode, kBigBytes, kLocaltimeFragment);
  PutTestInode(image, kEmptyInode, kTestFileMode, 0, kLocaltimeFragment);
  PutTestInode(image, kLaterGroupInode, kTestFileMode, kLocaltimeBytes, kLaterGroupFragment);
  std::ranges::fill(image.Bytes().subspan(LocaltimeOffset(), kLocaltimeBytes), kFill);
}

void TestFinds() {
  MemoryNextImage image;
  PutFileSystem(image);
  const auto found = FindNextFile(image, "/private/etc/localtime");
  Check(found.has_value() && found->offset == LocaltimeOffset() && found->size == kLocaltimeBytes, kName,
        "a file is found by its path: where its first fragment is, and its size");
  std::array<std::byte, kLocaltimeBytes> contents{};
  Check(found.has_value() && image.Read(found->offset, contents) && std::ranges::all_of(contents, [](std::byte byte) { return byte == kFill; }),
        kName, "and the bytes there are the file's");
  const auto relative = FindNextFile(image, "private//etc/localtime");
  Check(relative.has_value() && relative->offset == LocaltimeOffset(), kName, "a path without the first slash, or with a doubled one, is the same");
  const auto later = FindNextFile(image, "/private/etc/later");
  Check(later.has_value() && later->offset == TestFragmentPlace(kLaterGroupFragment), kName,
        "a file whose inode is in the second cylinder group is found");
  const auto longer = FindNextFile(image, "/private/etc/localtime.x");
  Check(longer.has_value() && longer->size == kLocaltimeBytes, kName, "a name that starts like another is the name it is");
}

void TestNotFound() {
  MemoryNextImage image;
  PutFileSystem(image);
  Check(!FindNextFile(image, "/private/etc/missing") && !FindNextFile(image, "/nothing/etc/localtime"), kName,
        "a name that isn't there is not found");
  Check(!FindNextFile(image, "/private/etc") && !FindNextFile(image, "/") && !FindNextFile(image, ""), kName,
        "a directory is not a file");
  Check(!FindNextFile(image, "/private/etc/localtime/x"), kName, "a file is not a directory");
  Check(!FindNextFile(image, "/private/etc/big"), kName, "a file larger than a block is not found");
  Check(!FindNextFile(image, "/private/etc/empty"), kName, "an empty file is not found");
  Check(!FindNextFile(image, "/private/etc/" + std::string(256, 'x')), kName, "a name longer than 255 characters is not found");
}

void TestLinks() {
  MemoryNextImage image;
  PutFileSystem(image);
  const auto through = FindNextFile(image, "/etc/localtime");
  Check(through.has_value() && through->offset == LocaltimeOffset() && through->size == kLocaltimeBytes, kName,
        "a relative link on the way, as `/etc` to `private/etc`, is followed from the directory it is in");
  const auto absolute = FindNextFile(image, "/private/etc/zone");
  Check(absolute.has_value() && absolute->offset == LocaltimeOffset(), kName,
        "a link at the end to an absolute path, through another link, gives the file it points to, as Preferences leaves `localtime`");
  const auto block = FindNextFile(image, "/private/etc/block");
  Check(block.has_value() && block->offset == LocaltimeOffset(), kName, "a link whose target is in a block, not in its inode, is followed");
  const auto up = FindNextFile(image, "/etc/up");
  Check(up.has_value() && up->offset == LocaltimeOffset(), kName, "a relative link through `..` is followed");
  Check(!FindNextFile(image, "/private/etc/loop"), kName, "a link that leads back to itself is given up, not followed forever");
  Check(!FindNextFile(image, "/private/etc/nowhere"), kName, "a link to a name that isn't there gives nothing");
  Check(!FindNextFile(image, "/etc"), kName, "a link to a directory is not a file");
}

/**
 * @brief The test image's bytes, to compare a whole image before and after.
 * @param image The image.
 * @return A copy of them.
 */
std::vector<std::byte> Copy(MemoryNextImage &image) { return {image.Bytes().begin(), image.Bytes().end()}; }

/**
 * @brief Whether the contents of `localtime` and `later` are as the test image has them.
 * @param before The image's bytes before.
 * @param image The image now.
 * @return `true` if both files' blocks are byte for byte as before.
 */
bool ContentsKept(const std::vector<std::byte> &before, MemoryNextImage &image) {
  const auto same = [&](std::uint32_t fragment) {
    const auto place = static_cast<std::ptrdiff_t>(TestFragmentPlace(fragment));
    return std::ranges::equal(std::span{before}.subspan(static_cast<std::size_t>(place), kTestBlockBytes),
                              image.Bytes().subspan(static_cast<std::size_t>(place), kTestBlockBytes));
  };
  return same(kLocaltimeFragment) && same(kLaterGroupFragment);
}

void TestPointFastLink() {
  MemoryNextImage image;
  PutFileSystem(image);
  const std::vector<std::byte> before = Copy(image);
  Check(PointNextName(image, "/private/etc/zone", "/etc/later"), kName, "a fast link is pointed at another file");
  const auto now = FindNextFile(image, "/private/etc/zone");
  Check(now.has_value() && now->offset == TestFragmentPlace(kLaterGroupFragment), kName, "and leads to it");
  Check(ContentsKept(before, image), kName, "and no file's contents change, neither the old target's nor the new one's");
  Check(PointNextName(image, "/private/etc/zone", "/private/etc/localtime") && FindNextFile(image, "/private/etc/zone")->offset == LocaltimeOffset(),
        kName, "a longer target than before replaces the shorter one");
}

void TestPointHardLink() {
  MemoryNextImage image;
  PutFileSystem(image);
  PutTestLinkCount(image, kLocaltimeInode, 2);
  PutTestLinkCount(image, kLaterGroupInode, 1);
  const std::vector<std::byte> before = Copy(image);
  Check(PointNextName(image, "/private/etc/localtime", "/etc/later"), kName, "a hard link is pointed at another file");
  const auto now = FindNextFile(image, "/private/etc/localtime");
  Check(now.has_value() && now->offset == TestFragmentPlace(kLaterGroupFragment), kName, "and leads to it");
  Check(TestLinkCount(image, kLocaltimeInode) == 1 && TestLinkCount(image, kLaterGroupInode) == 2, kName,
        "the old file is named once less, the new one once more");
  Check(ContentsKept(before, image) && FindNextFile(image, "/private/etc/localtime.x")->offset == LocaltimeOffset(), kName,
        "no file's contents change, and the old file's other name still leads to it");
  Check(PointNextName(image, "/private/etc/localtime", "/private/etc/later") && TestLinkCount(image, kLaterGroupInode) == 2, kName,
        "a name already leading to the file stays as it is");
}

void TestPointRefused() {
  MemoryNextImage image;
  PutFileSystem(image);
  PutTestLinkCount(image, kLocaltimeInode, 1);
  const std::vector<std::byte> before = Copy(image);
  Check(!PointNextName(image, "/private/etc/zone", "/private/etc/missing"), kName, "a target that isn't there is refused");
  Check(!PointNextName(image, "/private/etc/zone", "/private/etc"), kName, "so is a target that is a directory");
  Check(!PointNextName(image, "/private/etc/zone", "/private" + std::string(60, '/') + "etc/localtime"), kName,
        "and a target path longer than a fast link holds, though it leads to a file");
  Check(!PointNextName(image, "/private/etc/block", "/private/etc/later"), kName, "a link with its target in a block is not changed");
  Check(!PointNextName(image, "/private/etc", "/private/etc/later") && !PointNextName(image, "/", "/private/etc/later"), kName,
        "a directory or the root is not pointed elsewhere");
  Check(!PointNextName(image, "/private/etc/missing", "/private/etc/later"), kName, "nor is a name that isn't there made");
  Check(!PointNextName(image, "/private/etc/later", "/private/etc/localtime"), kName, "a file whose count of names is 0 is not counted below it");
  Check(std::ranges::equal(before, image.Bytes()), kName, "and none of these changes a byte");
}

void TestBadImages() {
  MemoryNextImage blank;
  Check(!FindNextFile(blank, "/private/etc/localtime"), kName, "an image of zeros has no label");
  MemoryNextImage version;
  PutFileSystem(version);
  version.Bytes()[3] = std::byte{'2'};
  Check(!FindNextFile(version, "/private/etc/localtime"), kName, "a label of another version is left alone");
  MemoryNextImage unused;
  PutFileSystem(unused);
  unused.Bytes()[kTestLabelRootPlace] = std::byte{'b'};
  Check(!FindNextFile(unused, "/private/etc/localtime"), kName, "a root partition the disk doesn't use is left alone");
  unused.Bytes()[kTestLabelRootPlace] = std::byte{'i'};
  Check(!FindNextFile(unused, "/private/etc/localtime"), kName, "a root partition past `h` is left alone");
  MemoryNextImage no_ufs;
  PutFileSystem(no_ufs);
  StoreBigEndian<std::uint32_t>(no_ufs.Bytes().subspan(kTestPartitionStart + kTestSuperblockPlace, kTestSuperblockBytes), kTestSuperblockMagicPlace, 0);
  Check(!FindNextFile(no_ufs, "/private/etc/localtime"), kName, "a partition without the UFS magic is left alone");
  MemoryNextImage bigger;
  PutFileSystem(bigger);
  StoreBigEndian<std::uint32_t>(bigger.Bytes().subspan(kTestPartitionStart + kTestSuperblockPlace, kTestSuperblockBytes), kTestSuperblockBlockBytesPlace, 2 * kTestBlockBytes);
  Check(!FindNextFile(bigger, "/private/etc/localtime"), kName, "blocks larger than the NeXT's own are left alone");
  MemoryNextImage short_image;
  PutFileSystem(short_image);
  short_image.Truncate(TestFragmentPlace(kEtcFragment));
  Check(!FindNextFile(short_image, "/private/etc/localtime"), kName, "an image that ends before a directory's block gives nothing");
}

}  // namespace

int main() {
  TestFinds();
  TestNotFound();
  TestLinks();
  TestPointFastLink();
  TestPointHardLink();
  TestPointRefused();
  TestBadImages();
  return prvsly::test::Finish();
}
