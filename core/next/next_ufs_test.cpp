//
// next_ufs_test.cpp
//
// Tests finding a file in the UFS of a NeXT disk image (core/next/next_ufs.hpp)
// in a small image built in memory: a file by its path, in the first and in a
// later cylinder group, names that are not there, what is not a directory or
// a regular file, a file that is empty or larger than a block, a deleted
// entry of the same name, and images with no label, a label with no root
// partition, no UFS, or that end too soon.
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
using prvsly::next::MemoryNextImage;
using prvsly::next::PutTestDirectory;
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
/// An inode in the second cylinder group.
constexpr std::uint32_t kLaterGroupInode = kTestInodesPerGroup + 8;

/// The fragments the contents lie in: the first group's, and the second's.
constexpr std::uint32_t kRootFragment = 32;
constexpr std::uint32_t kPrivateFragment = 33;
constexpr std::uint32_t kEtcFragment = 34;
constexpr std::uint32_t kLocaltimeFragment = 40;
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
  PutTestDirectory(image, kRootFragment, {{kTestRootInode, "."}, {kTestRootInode, ".."}, {kPrivateInode, "private"}});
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
                    {kLocaltimeInode, "localtime.x"}});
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
  TestBadImages();
  return prvsly::test::Finish();
}
