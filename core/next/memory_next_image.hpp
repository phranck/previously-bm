/**
 * @file memory_next_image.hpp
 * @brief A small NeXT disk image built in memory, for the tests that read a UFS (`next_ufs.hpp`).
 *
 * The image has a `dlV3` label whose root partition `a` starts after a front
 * of `kTestFrontSectors` sectors, and a UFS there with blocks of
 * `kTestBlockBytes` in fragments of `kTestFragmentBytes`, two cylinder groups
 * and `kTestInodesPerGroup` inodes in each. A test puts inodes, directories
 * and file contents into it by their numbers and fragments, so it lays out
 * whatever tree it needs. The places of the label's and the superblock's
 * fields are written out here as the 4.3BSD and NeXT headers have them, apart
 * from `next_ufs.cpp`, so a test checks the reader against the format and not
 * against itself.
 *
 * Only tests include this file.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NEXT_MEMORY_NEXT_IMAGE_HPP_
#define PRVSLY_CORE_NEXT_MEMORY_NEXT_IMAGE_HPP_

#include "core/memory/big_endian.hpp"
#include "core/next/next_ufs.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace prvsly::next {

/// Where the label holds the disk's sector size: byte `0x5C` (`d_secsize`).
inline constexpr std::size_t kTestLabelSectorBytesPlace = 0x5C;
/// Where the label holds the sectors in front of the partitions: byte `0x70` (`d_front`).
inline constexpr std::size_t kTestLabelFrontPlace = 0x70;
/// Where the label holds the letter of the root partition: byte `0xBC` (`d_rootpartition`).
inline constexpr std::size_t kTestLabelRootPlace = 0xBC;
/// Where the label's eight partitions start: byte `0xBE`.
inline constexpr std::size_t kTestLabelPartitionsPlace = 0xBE;
/// The bytes of one partition in the label: `46`.
inline constexpr std::size_t kTestPartitionBytes = 46;
/// The partitions a label has: `8`, `'a'` to `'h'`.
inline constexpr std::size_t kTestPartitionCount = 8;
/// The base of a partition the disk doesn't use: `0xFFFFFFFF`.
inline constexpr std::uint32_t kTestPartitionUnused = 0xFFFFFFFFU;
/// The image's sector size: `1024` bytes, the NeXT's own.
inline constexpr std::uint32_t kTestSectorBytes = 1024;
/// The sectors in front of the partitions: `4`.
inline constexpr std::uint16_t kTestFrontSectors = 4;
/// Where the root partition starts, in bytes of the image: `4096`.
inline constexpr std::uint64_t kTestPartitionStart = std::uint64_t{kTestFrontSectors} * kTestSectorBytes;

/// The block size: `4096` bytes, in `kTestFragmentsPerBlock` fragments.
inline constexpr std::uint32_t kTestBlockBytes = 4096;
/// The fragment size: `512` bytes.
inline constexpr std::uint32_t kTestFragmentBytes = 512;
/// The fragments in a block: `8`.
inline constexpr std::uint32_t kTestFragmentsPerBlock = kTestBlockBytes / kTestFragmentBytes;
/// The inodes in a cylinder group: `32`.
inline constexpr std::uint32_t kTestInodesPerGroup = 32;
/// The fragments in a cylinder group: `512`.
inline constexpr std::uint32_t kTestFragmentsPerGroup = 512;
/// The cylinder groups the image has: `2`.
inline constexpr std::uint32_t kTestGroups = 2;
/// The first inode block in a group, in fragments from the group's start: `16` (`fs_iblkno`).
inline constexpr std::uint32_t kTestInodeBlockFragment = 16;
/// Where the superblock lies in the partition: `8192` bytes in (`SBLOCK`).
inline constexpr std::uint64_t kTestSuperblockPlace = 8192;
/// The bytes of the superblock up to the end of its magic: `1376`.
inline constexpr std::size_t kTestSuperblockBytes = 1376;
/// Where the superblock holds its magic: byte `1372` (`fs_magic`).
inline constexpr std::size_t kTestSuperblockMagicPlace = 1372;
/// Where it holds the first inode block in a group: byte `16` (`fs_iblkno`).
inline constexpr std::size_t kTestSuperblockInodeBlockPlace = 16;
/// Where it holds the offset of a group's start per group: byte `24` (`fs_cgoffset`).
inline constexpr std::size_t kTestSuperblockGroupOffsetPlace = 24;
/// Where it holds the mask that offset goes through: byte `28` (`fs_cgmask`).
inline constexpr std::size_t kTestSuperblockGroupMaskPlace = 28;
/// Where it holds the block size: byte `48` (`fs_bsize`).
inline constexpr std::size_t kTestSuperblockBlockBytesPlace = 48;
/// Where it holds the fragment size: byte `52` (`fs_fsize`).
inline constexpr std::size_t kTestSuperblockFragmentBytesPlace = 52;
/// Where it holds the fragments in a block: byte `56` (`fs_frag`).
inline constexpr std::size_t kTestSuperblockFragmentsPerBlockPlace = 56;
/// Where it holds the inodes in a group: byte `184` (`fs_ipg`).
inline constexpr std::size_t kTestSuperblockInodesPerGroupPlace = 184;
/// Where it holds the fragments in a group: byte `188` (`fs_fpg`).
inline constexpr std::size_t kTestSuperblockFragmentsPerGroupPlace = 188;
/// The UFS magic: `0x011954`.
inline constexpr std::uint32_t kTestUfsMagic = 0x011954U;
/// The bytes of an inode: `128`.
inline constexpr std::uint32_t kTestInodeBytes = 128;
/// Where an inode holds its mode: byte `0`.
inline constexpr std::size_t kTestInodeModePlace = 0;
/// Where an inode holds how many directory entries name it: byte `2` (`di_nlink`).
inline constexpr std::size_t kTestInodeLinksPlace = 2;
/// Where an inode holds its size: byte `8`.
inline constexpr std::size_t kTestInodeSizePlace = 8;
/// Where an inode holds the fragment of its first direct block: byte `40`.
inline constexpr std::size_t kTestInodeDirectPlace = 40;
/// The bytes of a directory entry before its name: `8`.
inline constexpr std::size_t kTestEntryHeaderBytes = 8;
/// Where an entry holds its length: byte `4`.
inline constexpr std::size_t kTestEntryLengthPlace = 4;
/// Where an entry holds its name's length: byte `6`.
inline constexpr std::size_t kTestEntryNameLengthPlace = 6;
/// The entries' length is a multiple of this: `4`.
inline constexpr std::size_t kTestEntryAlignment = 4;
/// The bytes of every directory's one block in the image: `512`, one fragment.
inline constexpr std::uint32_t kTestDirectoryBytes = 512;
/// The mode of a directory, `drwxr-xr-x`: `0x41ED`.
inline constexpr std::uint16_t kTestDirectoryMode = 0x41ED;
/// The mode of a regular file, `-rw-r--r--`: `0x81A4`.
inline constexpr std::uint16_t kTestFileMode = 0x81A4;
/// The mode of a symbolic link, `lrwxrwxrwx`: `0xA1FF`.
inline constexpr std::uint16_t kTestLinkMode = 0xA1FF;
/// Where an inode holds its flags: byte `100` (`di_icflags` of Mach's `dinode`).
inline constexpr std::size_t kTestInodeFlagsPlace = 100;
/// The flag of a link whose target is in the inode, from byte `40` on: `1` (`IC_FASTLINK`).
inline constexpr std::uint32_t kTestFastLinkFlag = 1;
/// The longest target a fast link holds in its inode: `60` bytes, the direct and indirect block numbers.
inline constexpr std::size_t kTestFastLinkBytesMax = 60;
/// The inode of the root directory: `2`.
inline constexpr std::uint32_t kTestRootInode = 2;
/// The image's bytes: the label's sector, the front, and the groups.
inline constexpr std::size_t kTestImageBytes = kTestPartitionStart + std::size_t{kTestGroups} * kTestFragmentsPerGroup * kTestFragmentBytes;

/** @brief A disk image in memory, readable and writable as `FindNextFile()` reads it. */
class MemoryNextImage final : public ImageStorage {
public:
  /** @brief An image of `kTestImageBytes` zeros, which has no label yet. */
  MemoryNextImage() : m_Bytes(kTestImageBytes, std::byte{0}) {}

  /**
   * @brief Reads bytes of the image.
   * @param offset Where they start.
   * @param out Where they go, whole.
   * @return `false` if the image ends before @p out is filled.
   */
  [[nodiscard]] bool Read(std::uint64_t offset, std::span<std::byte> out) override {
    if (offset > m_Bytes.size() || out.size() > m_Bytes.size() - offset) {
      return false;
    }
    std::copy_n(m_Bytes.begin() + static_cast<std::ptrdiff_t>(offset), out.size(), out.begin());
    return true;
  }

  /**
   * @brief Writes bytes into the image.
   * @param offset Where they start.
   * @param data The bytes.
   * @return `false` if the image ends before all are written.
   */
  [[nodiscard]] bool Write(std::uint64_t offset, std::span<const std::byte> data) override {
    if (offset > m_Bytes.size() || data.size() > m_Bytes.size() - offset) {
      return false;
    }
    std::ranges::copy(data, m_Bytes.begin() + static_cast<std::ptrdiff_t>(offset));
    return true;
  }

  /**
   * @brief The bytes, to build and change the image.
   * @return All of them.
   */
  [[nodiscard]] std::span<std::byte> Bytes() { return m_Bytes; }

  /**
   * @brief The image as text, for a store that keeps a file's bytes in a string.
   * @return A copy of every byte.
   */
  [[nodiscard]] std::string Text() const {
    std::string text(m_Bytes.size(), '\0');
    std::ranges::transform(m_Bytes, text.begin(), [](std::byte byte) { return static_cast<char>(byte); });
    return text;
  }

  /**
   * @brief Cuts the image short.
   * @param bytes The size it keeps, at most its size.
   */
  void Truncate(std::size_t bytes) { m_Bytes.resize(bytes); }

private:
  std::vector<std::byte> m_Bytes;  ///< The image's bytes; `kTestImageBytes` zeros at the start.
};

/**
 * @brief Where a fragment of the partition is in the image.
 * @param fragment The fragment's number.
 * @return Its place in bytes from the image's start.
 */
[[nodiscard]] inline std::uint64_t TestFragmentPlace(std::uint32_t fragment) {
  return kTestPartitionStart + std::uint64_t{fragment} * kTestFragmentBytes;
}

/**
 * @brief Writes the label and the superblock, with no file in the file system yet.
 * @param image The image, blank.
 */
inline void PutTestLabelAndSuperblock(MemoryNextImage &image) {
  const std::span<std::byte> label = image.Bytes().first(kTestLabelPartitionsPlace + kTestPartitionCount * kTestPartitionBytes);
  std::ranges::transform(std::string_view{"dlV3"}, label.begin(), [](char character) { return static_cast<std::byte>(character); });
  StoreBigEndian<std::uint32_t>(label, kTestLabelSectorBytesPlace, kTestSectorBytes);
  StoreBigEndian<std::uint16_t>(label, kTestLabelFrontPlace, kTestFrontSectors);
  label[kTestLabelRootPlace] = std::byte{'a'};
  // Partition `a` starts at base 0; the others are unused.
  for (std::size_t partition = 1; partition < kTestPartitionCount; ++partition) {
    StoreBigEndian<std::uint32_t>(label, kTestLabelPartitionsPlace + partition * kTestPartitionBytes, kTestPartitionUnused);
  }
  const std::span<std::byte> superblock = image.Bytes().subspan(kTestPartitionStart + kTestSuperblockPlace, kTestSuperblockBytes);
  StoreBigEndian<std::uint32_t>(superblock, kTestSuperblockInodeBlockPlace, kTestInodeBlockFragment);
  StoreBigEndian<std::uint32_t>(superblock, kTestSuperblockGroupOffsetPlace, 0);
  StoreBigEndian<std::uint32_t>(superblock, kTestSuperblockGroupMaskPlace, 0);
  StoreBigEndian<std::uint32_t>(superblock, kTestSuperblockBlockBytesPlace, kTestBlockBytes);
  StoreBigEndian<std::uint32_t>(superblock, kTestSuperblockFragmentBytesPlace, kTestFragmentBytes);
  StoreBigEndian<std::uint32_t>(superblock, kTestSuperblockFragmentsPerBlockPlace, kTestFragmentsPerBlock);
  StoreBigEndian<std::uint32_t>(superblock, kTestSuperblockInodesPerGroupPlace, kTestInodesPerGroup);
  StoreBigEndian<std::uint32_t>(superblock, kTestSuperblockFragmentsPerGroupPlace, kTestFragmentsPerGroup);
  StoreBigEndian<std::uint32_t>(superblock, kTestSuperblockMagicPlace, kTestUfsMagic);
}

/**
 * @brief An inode's bytes in the image.
 * @param image The image.
 * @param number The inode's number, below `kTestGroups * kTestInodesPerGroup`.
 * @return Its `kTestInodeBytes` bytes.
 */
[[nodiscard]] inline std::span<std::byte> TestInodeBytes(MemoryNextImage &image, std::uint32_t number) {
  const std::uint32_t group = number / kTestInodesPerGroup;
  const std::uint32_t in_group = number % kTestInodesPerGroup;
  const std::uint64_t place = TestFragmentPlace(group * kTestFragmentsPerGroup + kTestInodeBlockFragment) + std::uint64_t{in_group} * kTestInodeBytes;
  return image.Bytes().subspan(place, kTestInodeBytes);
}

/**
 * @brief Writes an inode.
 * @param image The image.
 * @param number The inode's number, below `kTestGroups * kTestInodesPerGroup`.
 * @param mode Its mode, such as `kTestDirectoryMode` or `kTestFileMode`.
 * @param size Its size in bytes.
 * @param fragment The fragment of its first direct block.
 */
inline void PutTestInode(MemoryNextImage &image, std::uint32_t number, std::uint16_t mode, std::uint64_t size, std::uint32_t fragment) {
  const std::span<std::byte> inode = TestInodeBytes(image, number);
  StoreBigEndian<std::uint16_t>(inode, kTestInodeModePlace, mode);
  StoreBigEndian<std::uint64_t>(inode, kTestInodeSizePlace, size);
  StoreBigEndian<std::uint32_t>(inode, kTestInodeDirectPlace, fragment);
}

/**
 * @brief Writes how many directory entries name an inode.
 * @param image The image.
 * @param number The inode.
 * @param links The count.
 */
inline void PutTestLinkCount(MemoryNextImage &image, std::uint32_t number, std::uint16_t links) {
  StoreBigEndian<std::uint16_t>(TestInodeBytes(image, number), kTestInodeLinksPlace, links);
}

/**
 * @brief How many directory entries name an inode, as its inode says.
 * @param image The image.
 * @param number The inode.
 * @return The count.
 */
[[nodiscard]] inline std::uint16_t TestLinkCount(MemoryNextImage &image, std::uint32_t number) {
  return LoadBigEndian<std::uint16_t>(TestInodeBytes(image, number), kTestInodeLinksPlace);
}

/**
 * @brief Writes a directory's block of `kTestDirectoryBytes`.
 * @param image The image.
 * @param fragment Where the block is.
 * @param entries The entries' inodes and names, in order; the last one's length reaches the end of the block, and an inode of `0` is a deleted entry.
 */
inline void PutTestDirectory(MemoryNextImage &image, std::uint32_t fragment, const std::vector<std::pair<std::uint32_t, std::string>> &entries) {
  const std::span<std::byte> block = image.Bytes().subspan(TestFragmentPlace(fragment), kTestDirectoryBytes);
  std::size_t place = 0;
  for (std::size_t index = 0; index < entries.size(); ++index) {
    const auto &[number, name] = entries[index];
    // The name ends in a `0` byte, and the entry is padded to `kTestEntryAlignment`.
    const std::size_t natural = (kTestEntryHeaderBytes + name.size() + 1 + kTestEntryAlignment - 1) / kTestEntryAlignment * kTestEntryAlignment;
    const std::size_t length = index + 1 == entries.size() ? kTestDirectoryBytes - place : natural;
    StoreBigEndian<std::uint32_t>(block, place, number);
    StoreBigEndian<std::uint16_t>(block, place + kTestEntryLengthPlace, static_cast<std::uint16_t>(length));
    StoreBigEndian<std::uint16_t>(block, place + kTestEntryNameLengthPlace, static_cast<std::uint16_t>(name.size()));
    std::ranges::transform(name, block.subspan(place + kTestEntryHeaderBytes).begin(), [](char character) { return static_cast<std::byte>(character); });
    place += length;
  }
}

/**
 * @brief Writes a file's inode and its contents in one block.
 * @param image The image.
 * @param number The file's inode.
 * @param fragment Where its block is.
 * @param contents What it holds, at most `kTestBlockBytes`.
 */
inline void PutTestFile(MemoryNextImage &image, std::uint32_t number, std::uint32_t fragment, std::string_view contents) {
  PutTestInode(image, number, kTestFileMode, contents.size(), fragment);
  std::ranges::transform(contents, image.Bytes().subspan(TestFragmentPlace(fragment)).begin(),
                         [](char character) { return static_cast<std::byte>(character); });
}

/**
 * @brief Writes a symbolic link whose target is in its inode, as NeXTSTEP writes a short one.
 * @param image The image.
 * @param number The link's inode.
 * @param target Where it points, at most `kTestFastLinkBytesMax` characters.
 */
inline void PutTestFastLink(MemoryNextImage &image, std::uint32_t number, std::string_view target) {
  PutTestInode(image, number, kTestLinkMode, target.size(), 0);
  const std::span<std::byte> inode = TestInodeBytes(image, number);
  std::ranges::transform(target, inode.subspan(kTestInodeDirectPlace, kTestFastLinkBytesMax).begin(),
                         [](char character) { return static_cast<std::byte>(character); });
  StoreBigEndian<std::uint32_t>(inode, kTestInodeFlagsPlace, kTestFastLinkFlag);
}

/**
 * @brief Writes a symbolic link whose target is in a block, as a link without the fast flag keeps it.
 * @param image The image.
 * @param number The link's inode.
 * @param fragment Where its block is.
 * @param target Where it points, at most `kTestBlockBytes` characters.
 */
inline void PutTestBlockLink(MemoryNextImage &image, std::uint32_t number, std::uint32_t fragment, std::string_view target) {
  PutTestFile(image, number, fragment, target);
  PutTestInode(image, number, kTestLinkMode, target.size(), fragment);
}

}  // namespace prvsly::next

#endif  // PRVSLY_CORE_NEXT_MEMORY_NEXT_IMAGE_HPP_
