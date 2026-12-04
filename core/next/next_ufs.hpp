/**
 * @file next_ufs.hpp
 * @brief Finds a file in the UFS of a NeXT disk image, and points a name at
 *        another file.
 *
 * A NeXT hard disk image starts with a disk label (`dlV3`) that names the
 * root partition. The partition holds a 4.3BSD UFS, big endian, whose first
 * superblock lies 8 KiB into it. `FindNextFile()` follows a path from the
 * root directory, following symbolic links on the way, and says where the
 * first bytes of a small file are in the image. `PointNextName()` makes a
 * name lead to another file that is already there. Neither needs the file
 * system mounted, and neither takes or frees a block or an inode, so no
 * block map, cylinder group or superblock changes.
 *
 * Only what the NeXT's own disks use is understood: label version 3, a
 * superblock with the magic `0x011954`, directories and files whose blocks
 * are among the inode's twelve direct ones, and symbolic links whose target
 * is in the inode (Mach's fast links) or in their first block. Pure
 * computation over an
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

/**
 * @brief Makes a name in the root partition of a NeXT disk image lead to
 *        another regular file that is already there, as `ln -sf` or `ln -f`
 *        would, without taking or freeing a block or an inode.
 *
 * Links on the way to either are followed, and one at the end of
 * @p target_path; the name itself is not followed. No file's contents
 * change. Where the name is a fast symbolic link, its inode takes
 * @p target_path as its new target and size, as NeXTSTEP's Preferences relink
 * `localtime`. Where it is a regular file, its directory entry takes the
 * target's inode, the target's count of entries goes up by one and the old
 * file's goes down by one, as a hard link made anew leaves them. A name
 * already leading to the target stays as it is.
 *
 * @param image The image.
 * @param name_path The name's path from the root, as `FindNextFile()` takes
 *        one.
 * @param target_path The other file's path, which a link holds as it is: an
 *        absolute one, or one relative to the name's directory.
 * @return `true` once the name leads to the file; `false` where nothing was
 *         written because the image or either path is not as
 *         `FindNextFile()` needs, the target is not a regular file, the name
 *         is the root or neither a fast link nor a regular file, the target
 *         path is longer than a fast link holds (`60` bytes), or a count
 *         would leave its range; `false` as well where a write failed.
 */
[[nodiscard]] bool PointNextName(ImageStorage &image, std::string_view name_path, std::string_view target_path);

}  // namespace prvsly::next

#endif  // PRVSLY_CORE_NEXT_NEXT_UFS_HPP_
