/**
 * @file next_ufs.hpp
 * @brief Finds a file in the UFS of a NeXT disk image.
 *
 * A NeXT hard disk image starts with a disk label (`dlV3`) that names the
 * root partition. The partition holds a 4.3BSD UFS, big endian, whose first
 * superblock lies 8 KiB into it. `FindNextFile()` follows a path from the
 * root directory, following symbolic links on the way, and says where the
 * first bytes of a small file are in the image, so a file's contents can be replaced in place without the file
 * system being mounted. Nothing in the file system changes but those bytes:
 * no inode, no block map and no directory is written.
 *
 * Only what the NeXT's own disks use is understood: label version 3, a
 * superblock with the magic `0x011954`, directories and files whose blocks
 * are among the inode's twelve direct ones, and symbolic links whose target
 * is in the inode (Mach's fast links) or in their first block. Pure computation over an
 * `ImageStorage`, so `core/next/next_ufs_test.cpp` tests it on the host with
 * a small image built in memory.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NEXT_NEXT_UFS_HPP_
#define PRVSLY_CORE_NEXT_NEXT_UFS_HPP_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::next {

/** @brief Where the bytes of a disk image are read and written: a file on the card, or memory in a test. */
class ImageStorage {
public:
  ImageStorage() = default;
  ImageStorage(const ImageStorage &) = delete;
  ImageStorage &operator=(const ImageStorage &) = delete;
  ImageStorage(ImageStorage &&) = delete;
  ImageStorage &operator=(ImageStorage &&) = delete;
  virtual ~ImageStorage() = default;

  /**
   * @brief Reads bytes of the image.
   * @param offset Where they start, in bytes from the image's start; any.
   * @param out Where they go; all of it is filled or the read fails.
   * @return `true` once @p out is filled; `false` if the image ends before
   *         that or the read fails, and @p out is then unspecified.
   */
  [[nodiscard]] virtual bool Read(std::uint64_t offset, std::span<std::byte> out) = 0;

  /**
   * @brief Writes bytes into the image.
   * @param offset Where they start, in bytes from the image's start; any.
   * @param data The bytes.
   * @return `true` once all are written; `false` if they could not be.
   */
  [[nodiscard]] virtual bool Write(std::uint64_t offset, std::span<const std::byte> data) = 0;
};

/** @brief Where a file's bytes are in the image. */
struct FileExtent {
  /// Where the file's first byte is, in bytes from the image's start; `0` by
  /// default. The file's bytes follow without a gap.
  std::uint64_t offset = 0;
  /// The file's length in bytes, as its inode has it; `0` by default. At most
  /// a block, `kFileBlockBytesMax`.
  std::uint64_t size = 0;
};

/// The largest block of a UFS `FindNextFile()` reads: `8192` bytes, the size
/// of the NeXT's own. A file system with larger blocks is left alone, and so
/// is a file larger than one block.
inline constexpr std::uint32_t kFileBlockBytesMax = 8192;

/**
 * @brief Finds a small file by its path in the root partition of a NeXT disk
 *        image.
 *
 * A symbolic link on the path, at its end included, is followed: an absolute
 * target from the root, a relative one from the directory the link is in.
 * The file found is the one the last link points to, as NeXTSTEP opens it.
 *
 * Nothing is written, and nothing is found where the image has no `dlV3`
 * label, no UFS in the partition the label names as root, a directory or file
 * on the path that is not there, a directory component that is not a
 * directory, a final component that is not a regular file, a file that is
 * empty or larger than one block (`kFileBlockBytesMax`), more than eight
 * links on the way, or a path longer than `1024` bytes after a link.
 *
 * @param image The image.
 * @param path A path from the root, with `/` between its names, as
 *        `"/private/etc/zoneinfo/localtime"`; a name is at most `255`
 *        characters, and an empty name, as a second `/` in a row, is left out.
 * @return The file's place, or nothing.
 */
[[nodiscard]] std::optional<FileExtent> FindNextFile(ImageStorage &image, std::string_view path);

}  // namespace prvsly::next

#endif  // PRVSLY_CORE_NEXT_NEXT_UFS_HPP_
