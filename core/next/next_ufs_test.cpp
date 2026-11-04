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
using prvsly::next::FileExtent;
using prvsly::next::FindNextFile;
using prvsly::next::ImageStorage;
using prvsly::test::Check;

constexpr const char *kName = "next ufs";

// The label: where the fields are (as next_ufs.cpp reads them) and what the
// test image puts in them.
constexpr std::size_t kLabelSectorBytesPlace = 0x5C;
constexpr std::size_t kLabelFrontPlace = 0x70;
constexpr std::size_t kLabelRootPlace = 0xBC;
constexpr std::size_t kLabelPartitionsPlace = 0xBE;
constexpr std::size_t kPartitionBytes = 46;
constexpr std::uint32_t kSectorBytes = 1024;
constexpr std::uint16_t kFrontSectors = 4;
/// Where the root partition starts in the test image, in bytes.
constexpr std::uint64_t kPartitionStart = std::uint64_t{kFrontSectors} * kSectorBytes;

// The file system: a block of 4096 bytes in eight fragments of 512, two
// cylinder groups of 512 fragments each, and 32 inodes in each.
constexpr std::uint32_t kBlockBytes = 4096;
constexpr std::uint32_t kFragmentBytes = 512;
constexpr std::uint32_t kFragmentsPerBlock = 8;
constexpr std::uint32_t kInodesPerGroup = 32;
constexpr std::uint32_t kFragmentsPerGroup = 512;
constexpr std::uint32_t kInodeBlockFragment = 16;
constexpr std::uint64_t kSuperblockPlace = 8192;
constexpr std::uint32_t kInodeBytes = 128;
constexpr std::uint32_t kDirectoryBytes = 512;
constexpr std::uint16_t kDirectoryMode = 0x41ED;
constexpr std::uint16_t kFileMode = 0x81A4;
constexpr std::uint32_t kRootInode = 2;
/// The image's bytes: the label's sector, the front, and the two groups.
constexpr std::size_t kImageBytes = kPartitionStart + std::size_t{2} * kFragmentsPerGroup * kFragmentBytes;

/// The inodes of the test image's files and directories.
constexpr std::uint32_t kPrivateInode = 3;
constexpr std::uint32_t kEtcInode = 4;
constexpr std::uint32_t kLocaltimeInode = 5;
constexpr std::uint32_t kBigInode = 6;
constexpr std::uint32_t kEmptyInode = 7;
/// An inode in the second cylinder group.
constexpr std::uint32_t kLaterGroupInode = kInodesPerGroup + 8;

/// The fragments the contents lie in: the first group's, and the second's.
constexpr std::uint32_t kRootFragment = 32;
constexpr std::uint32_t kPrivateFragment = 33;
constexpr std::uint32_t kEtcFragment = 34;
constexpr std::uint32_t kLocaltimeFragment = 40;
constexpr std::uint32_t kLaterGroupFragment = kFragmentsPerGroup + 40;
constexpr std::uint32_t kLocaltimeBytes = 100;
constexpr std::uint32_t kBigBytes = kBlockBytes + 1;
/// A byte the contents of `localtime` are filled with.
constexpr std::byte kFill{0x5A};

/** @brief An image in memory. */
class MemoryImage final : public ImageStorage {
public:
  /** @brief An image of `kImageBytes` zeros. */
  MemoryImage() : m_Bytes(kImageBytes, std::byte{0}) {}

  [[nodiscard]] bool Read(std::uint64_t offset, std::span<std::byte> out) override {
    if (offset > m_Bytes.size() || out.size() > m_Bytes.size() - offset) {
      return false;
    }
    std::copy_n(m_Bytes.begin() + static_cast<std::ptrdiff_t>(offset), out.size(), out.begin());
    return true;
  }

  [[nodiscard]] bool Write(std::uint64_t offset, std::span<const std::byte> data) override {
    if (offset > m_Bytes.size() || data.size() > m_Bytes.size() - offset) {
      return false;
    }
    std::copy(data.begin(), data.end(), m_Bytes.begin() + static_cast<std::ptrdiff_t>(offset));
    return true;
  }

  /** @brief The bytes, to build and change the image. */
  std::span<std::byte> Bytes() { return m_Bytes; }

  /** @brief Cuts the image short. @param bytes The size it keeps. */
  void Truncate(std::size_t bytes) { m_Bytes.resize(bytes); }

private:
  std::vector<std::byte> m_Bytes;  ///< The image's bytes.
};

/**
 * @brief The place `localtime`'s bytes are at.
 * @return Their offset in the test image.
 */
std::uint64_t LocaltimeOffset() {
  return kPartitionStart + std::uint64_t{kLocaltimeFragment} * kFragmentBytes;
}

/**
 * @brief Writes an inode.
 * @param image The image.
 * @param number The inode's number.
 * @param mode Its mode.
 * @param size Its size in bytes.
 * @param fragment The fragment of its first direct block.
 */
void PutInode(MemoryImage &image, std::uint32_t number, std::uint16_t mode, std::uint64_t size, std::uint32_t fragment) {
  const std::uint32_t group = number / kInodesPerGroup;
  const std::uint32_t in_group = number % kInodesPerGroup;
  const std::uint64_t place = kPartitionStart + (std::uint64_t{group} * kFragmentsPerGroup + kInodeBlockFragment) * kFragmentBytes +
                              std::uint64_t{in_group} * kInodeBytes;
  const std::span<std::byte> inode = image.Bytes().subspan(place, kInodeBytes);
  StoreBigEndian<std::uint16_t>(inode, 0, mode);
  StoreBigEndian<std::uint64_t>(inode, 8, size);
  StoreBigEndian<std::uint32_t>(inode, 40, fragment);
}

/**
 * @brief Writes a directory's block.
 * @param image The image.
 * @param fragment Where the block is.
 * @param entries The entries' inodes and names, in order; the last one's
 *        length reaches the end of the block.
 */
void PutDirectory(MemoryImage &image, std::uint32_t fragment, const std::vector<std::pair<std::uint32_t, std::string>> &entries) {
  const std::span<std::byte> block = image.Bytes().subspan(kPartitionStart + std::uint64_t{fragment} * kFragmentBytes, kDirectoryBytes);
  std::size_t place = 0;
  for (std::size_t index = 0; index < entries.size(); ++index) {
    const auto &[number, name] = entries[index];
    const std::size_t natural = (8 + name.size() + 1 + 3) / 4 * 4;
    const std::size_t length = index + 1 == entries.size() ? kDirectoryBytes - place : natural;
    StoreBigEndian<std::uint32_t>(block, place, number);
    StoreBigEndian<std::uint16_t>(block, place + 4, static_cast<std::uint16_t>(length));
    StoreBigEndian<std::uint16_t>(block, place + 6, static_cast<std::uint16_t>(name.size()));
    std::ranges::transform(name, block.subspan(place + 8).begin(), [](char character) { return static_cast<std::byte>(character); });
    place += length;
  }
}

/**
 * @brief Makes the label and the superblock.
 * @param image The image, blank.
 */
void PutFileSystem(MemoryImage &image) {
  const std::span<std::byte> label = image.Bytes().first(kLabelPartitionsPlace + 8 * kPartitionBytes);
  std::ranges::transform(std::string_view{"dlV3"}, label.begin(), [](char character) { return static_cast<std::byte>(character); });
  StoreBigEndian<std::uint32_t>(label, kLabelSectorBytesPlace, kSectorBytes);
  StoreBigEndian<std::uint16_t>(label, kLabelFrontPlace, kFrontSectors);
  label[kLabelRootPlace] = std::byte{'a'};
  // Partition `a` starts at base 0; the others are unused.
  for (std::size_t partition = 1; partition < 8; ++partition) {
    StoreBigEndian<std::uint32_t>(label, kLabelPartitionsPlace + partition * kPartitionBytes, 0xFFFFFFFFU);
  }
  const std::span<std::byte> superblock = image.Bytes().subspan(kPartitionStart + kSuperblockPlace, 1376);
  StoreBigEndian<std::uint32_t>(superblock, 16, kInodeBlockFragment);
  StoreBigEndian<std::uint32_t>(superblock, 24, 0);
  StoreBigEndian<std::uint32_t>(superblock, 28, 0);
  StoreBigEndian<std::uint32_t>(superblock, 48, kBlockBytes);
  StoreBigEndian<std::uint32_t>(superblock, 52, kFragmentBytes);
  StoreBigEndian<std::uint32_t>(superblock, 56, kFragmentsPerBlock);
  StoreBigEndian<std::uint32_t>(superblock, 184, kInodesPerGroup);
  StoreBigEndian<std::uint32_t>(superblock, 188, kFragmentsPerGroup);
  StoreBigEndian<std::uint32_t>(superblock, 1372, 0x011954U);
  // /private/etc/localtime, /private/etc/big, /private/etc/empty, and
  // /private/etc/later in the second group, beside a deleted `localtime`.
  PutInode(image, kRootInode, kDirectoryMode, kDirectoryBytes, kRootFragment);
  PutDirectory(image, kRootFragment, {{kRootInode, "."}, {kRootInode, ".."}, {kPrivateInode, "private"}});
  PutInode(image, kPrivateInode, kDirectoryMode, kDirectoryBytes, kPrivateFragment);
  PutDirectory(image, kPrivateFragment, {{kPrivateInode, "."}, {kRootInode, ".."}, {kEtcInode, "etc"}});
  PutInode(image, kEtcInode, kDirectoryMode, kDirectoryBytes, kEtcFragment);
  PutDirectory(image, kEtcFragment,
               {{kEtcInode, "."},
                {kPrivateInode, ".."},
                {0, "localtime"},
                {kLocaltimeInode, "localtime"},
                {kBigInode, "big"},
                {kEmptyInode, "empty"},
                {kLaterGroupInode, "later"},
                {kLocaltimeInode, "localtime.x"}});
  PutInode(image, kLocaltimeInode, kFileMode, kLocaltimeBytes, kLocaltimeFragment);
  PutInode(image, kBigInode, kFileMode, kBigBytes, kLocaltimeFragment);
  PutInode(image, kEmptyInode, kFileMode, 0, kLocaltimeFragment);
  PutInode(image, kLaterGroupInode, kFileMode, kLocaltimeBytes, kLaterGroupFragment);
  std::ranges::fill(image.Bytes().subspan(LocaltimeOffset(), kLocaltimeBytes), kFill);
}

void TestFinds() {
  MemoryImage image;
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
  Check(later.has_value() && later->offset == kPartitionStart + std::uint64_t{kLaterGroupFragment} * kFragmentBytes, kName,
        "a file whose inode is in the second cylinder group is found");
  const auto longer = FindNextFile(image, "/private/etc/localtime.x");
  Check(longer.has_value() && longer->size == kLocaltimeBytes, kName, "a name that starts like another is the name it is");
}

void TestNotFound() {
  MemoryImage image;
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
  MemoryImage blank;
  Check(!FindNextFile(blank, "/private/etc/localtime"), kName, "an image of zeros has no label");
  MemoryImage version;
  PutFileSystem(version);
  version.Bytes()[3] = std::byte{'2'};
  Check(!FindNextFile(version, "/private/etc/localtime"), kName, "a label of another version is left alone");
  MemoryImage unused;
  PutFileSystem(unused);
  unused.Bytes()[kLabelRootPlace] = std::byte{'b'};
  Check(!FindNextFile(unused, "/private/etc/localtime"), kName, "a root partition the disk doesn't use is left alone");
  unused.Bytes()[kLabelRootPlace] = std::byte{'i'};
  Check(!FindNextFile(unused, "/private/etc/localtime"), kName, "a root partition past `h` is left alone");
  MemoryImage no_ufs;
  PutFileSystem(no_ufs);
  StoreBigEndian<std::uint32_t>(no_ufs.Bytes().subspan(kPartitionStart + kSuperblockPlace, 1376), 1372, 0);
  Check(!FindNextFile(no_ufs, "/private/etc/localtime"), kName, "a partition without the UFS magic is left alone");
  MemoryImage bigger;
  PutFileSystem(bigger);
  StoreBigEndian<std::uint32_t>(bigger.Bytes().subspan(kPartitionStart + kSuperblockPlace, 1376), 48, 2 * kBlockBytes);
  Check(!FindNextFile(bigger, "/private/etc/localtime"), kName, "blocks larger than the NeXT's own are left alone");
  MemoryImage short_image;
  PutFileSystem(short_image);
  short_image.Truncate(kPartitionStart + std::uint64_t{kEtcFragment} * kFragmentBytes);
  Check(!FindNextFile(short_image, "/private/etc/localtime"), kName, "an image that ends before a directory's block gives nothing");
}

}  // namespace

int main() {
  TestFinds();
  TestNotFound();
  TestBadImages();
  return prvsly::test::Finish();
}
