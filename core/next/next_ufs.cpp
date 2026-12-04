/**
 * @file next_ufs.cpp
 * @brief Finds a file in the UFS of a NeXT disk image: see `next_ufs.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/next/next_ufs.hpp"

#include "core/memory/big_endian.hpp"
#include "core/memory/heap_array.hpp"
#include "core/memory/span_at.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::next {

namespace {

/// The bytes a NeXT disk label starts with: `"dlV3"`, version 3 of the label.
constexpr std::string_view kLabelMagic = "dlV3";
/// Where the label holds the disk's sector size in bytes: byte `0x5C`, a
/// big-endian 32-bit number (`d_secsize` of the label's disk table).
constexpr std::size_t kLabelSectorBytesPlace = 0x5C;
/// Where the label holds the sectors in front of the partitions: byte
/// `0x70`, a big-endian 16-bit number (`d_front`). A partition's base counts
/// from after them.
constexpr std::size_t kLabelFrontPlace = 0x70;
/// Where the label holds the letter of the root partition: byte `0xBC`, `'a'`
/// to `'h'` (`d_rootpartition`).
constexpr std::size_t kLabelRootPartitionPlace = 0xBC;
/// Where the label's eight partitions start: byte `0xBE`, one after the
/// letter of the partition that is writable (`d_rwpartition`).
constexpr std::size_t kLabelPartitionsPlace = 0xBE;
/// The bytes of one partition in the label: `46`.
constexpr std::size_t kPartitionBytes = 46;
/// The partitions a label has: `8`, `'a'` to `'h'`.
constexpr std::size_t kPartitionCount = 8;
/// The letter of the first partition: `'a'`.
constexpr char kFirstPartitionLetter = 'a';
/// Where a partition holds its base, in sectors after the front: byte `0`
/// of the partition, a big-endian 32-bit number (`p_base`).
constexpr std::size_t kPartitionBasePlace = 0;
/// The base of a partition the disk doesn't use: `0xFFFFFFFF`.
constexpr std::uint32_t kPartitionUnused = 0xFFFFFFFFU;
/// The bytes of the label that are read: up to the end of the last partition.
constexpr std::size_t kLabelBytes = kLabelPartitionsPlace + kPartitionCount * kPartitionBytes;

/// Where the first superblock lies in the partition: `8192` bytes in
/// (`SBLOCK` in 4.3BSD's `fs.h`).
constexpr std::uint64_t kSuperblockOffset = 8192;
/// The bytes of the superblock that are read: up to the end of its magic.
constexpr std::size_t kSuperblockBytes = 1376;
/// Where the superblock holds its magic: byte `1372`, a big-endian 32-bit
/// number (`fs_magic`).
constexpr std::size_t kSuperblockMagicPlace = 1372;
/// The superblock's magic: `0x011954`, a UFS.
constexpr std::uint32_t kUfsMagic = 0x011954U;
/// Where the superblock holds the fragment of the first inode block in a
/// cylinder group, counted from the group's start: byte `16` (`fs_iblkno`).
constexpr std::size_t kSuperblockInodeBlockPlace = 16;
/// Where it holds the offset of a cylinder group's start, in fragments, per
/// group: byte `24` (`fs_cgoffset`).
constexpr std::size_t kSuperblockGroupOffsetPlace = 24;
/// Where it holds the mask `fs_cgoffset` is applied through: byte `28`
/// (`fs_cgmask`).
constexpr std::size_t kSuperblockGroupMaskPlace = 28;
/// Where it holds the block size in bytes: byte `48` (`fs_bsize`).
constexpr std::size_t kSuperblockBlockBytesPlace = 48;
/// Where it holds the fragment size in bytes: byte `52` (`fs_fsize`).
constexpr std::size_t kSuperblockFragmentBytesPlace = 52;
/// Where it holds the fragments in a block: byte `56` (`fs_frag`).
constexpr std::size_t kSuperblockFragmentsPerBlockPlace = 56;
/// Where it holds the inodes in a cylinder group: byte `184` (`fs_ipg`).
constexpr std::size_t kSuperblockInodesPerGroupPlace = 184;
/// Where it holds the fragments in a cylinder group: byte `188` (`fs_fpg`).
constexpr std::size_t kSuperblockFragmentsPerGroupPlace = 188;

/// The bytes of an inode: `128` (`struct dinode`).
constexpr std::uint32_t kInodeBytes = 128;
/// The inode of the root directory: `2`.
constexpr std::uint32_t kRootInode = 2;
/// Where an inode holds its mode: byte `0`, a big-endian 16-bit number.
constexpr std::size_t kInodeModePlace = 0;
/// Where it holds how many directory entries name it: byte `2`, a big-endian
/// 16-bit number (`di_nlink`).
constexpr std::size_t kInodeLinksPlace = 2;
/// The most directory entries one inode may have: `32767` (`LINK_MAX` of
/// 4.3BSD).
constexpr std::uint16_t kLinksPerInodeMax = 32767;
/// Where it holds its size in bytes: byte `8`, a big-endian 64-bit number.
constexpr std::size_t kInodeSizePlace = 8;
/// Where it holds the fragments of its direct blocks: byte `40`, twelve
/// big-endian 32-bit numbers; `0` for a block it doesn't have.
constexpr std::size_t kInodeDirectPlace = 40;
/// The direct blocks of an inode: `12`.
constexpr std::size_t kDirectBlocks = 12;
/// The part of the mode that tells what the file is: `0xF000`.
constexpr std::uint16_t kModeTypeMask = 0xF000U;
/// The type of a directory: `0x4000`.
constexpr std::uint16_t kModeDirectory = 0x4000U;
/// The type of a regular file: `0x8000`.
constexpr std::uint16_t kModeRegular = 0x8000U;
/// The type of a symbolic link: `0xA000`.
constexpr std::uint16_t kModeLink = 0xA000U;
/// Where an inode holds its flags: byte `100`, a big-endian 32-bit number
/// (`di_icflags` of Mach's `dinode`, which NeXTSTEP's UFS has).
constexpr std::size_t kInodeFlagsPlace = 100;
/// The flag of a link whose target is in the inode, over its block numbers
/// from byte `40` on, rather than in a block: `1` (`IC_FASTLINK`). NeXTSTEP
/// writes every short link so, `/etc` and the `localtime` Preferences leaves
/// among them.
constexpr std::uint32_t kFastLinkFlag = 1U;
/// Where a fast link's target is in the inode: byte `40`, where the block
/// numbers are otherwise.
constexpr std::size_t kFastLinkPlace = kInodeDirectPlace;
/// The longest target a fast link holds: `60` bytes, the twelve direct and
/// three indirect block numbers.
constexpr std::size_t kFastLinkBytesMax = 60;
/// The longest path followed, a link's target with what is left of the path
/// after it included: `1024` bytes (`MAXPATHLEN` of 4.3BSD).
constexpr std::size_t kPathBytesMax = 1024;
/// The links one search follows at most, so a loop of links ends: `8`
/// (`MAXSYMLINKS` of 4.3BSD).
constexpr std::size_t kLinksMax = 8;

/// The bytes of a directory entry before its name: `8`, the inode as a
/// big-endian 32-bit number, the entry's length as a 16-bit one and the
/// name's length as another.
constexpr std::size_t kEntryHeaderBytes = 8;
/// Where an entry holds its length: byte `4`.
constexpr std::size_t kEntryLengthPlace = 4;
/// Where an entry holds its name's length: byte `6`.
constexpr std::size_t kEntryNameLengthPlace = 6;
/// The entries' length is a multiple of this: `4`.
constexpr std::size_t kEntryAlignment = 4;
/// The longest name an entry holds: `255` characters.
constexpr std::size_t kNameBytesMax = 255;
/// What separates the names of a path: `'/'`.
constexpr char kPathSeparator = '/';

/** @brief A path built in place: a link's target joined with what is left of the path after the link. */
struct PathText {
  std::array<char, kPathBytesMax> characters{};  ///< The path's characters; all `'\0'` by default.
  std::size_t length = 0;                         ///< How many of them are the path; `0` by default.

  /**
   * @brief The path.
   * @return Its characters, valid until it is joined anew.
   */
  [[nodiscard]] std::string_view View() const { return {characters.data(), length}; }
};

/**
 * @brief Joins a link's target and the rest of the path after the link.
 * @param target The target; it does not lie in @p out.
 * @param rest What is left of the path; it does not lie in @p out.
 * @param out Where the joined path goes.
 * @return `false` if it is longer than `kPathBytesMax`, and @p out is then
 *         unspecified.
 */
bool JoinPath(std::string_view target, std::string_view rest, PathText &out) {
  if (target.size() + 1 + rest.size() > out.characters.size()) {
    return false;
  }
  const auto after_target = std::ranges::copy(target, out.characters.begin()).out;
  *after_target = kPathSeparator;
  std::ranges::copy(rest, std::next(after_target));
  out.length = target.size() + 1 + rest.size();
  return true;
}

/**
 * @brief Whether bytes spell a text.
 * @param bytes The bytes.
 * @param text The text.
 * @return `true` if they are the text's characters, as many as it has.
 */
bool Spell(std::span<const std::byte> bytes, std::string_view text) {
  return std::ranges::equal(bytes, text, [](std::byte byte, char character) {
    return std::to_integer<unsigned char>(byte) == static_cast<unsigned char>(character);
  });
}

/** @brief What the superblock and the label say of where things lie. */
struct Geometry {
  std::uint64_t partition_start = 0;      ///< Where the root partition starts, in bytes of the image; `0` by default.
  std::uint32_t block_bytes = 0;          ///< The block size in bytes; `0` by default.
  std::uint32_t fragment_bytes = 0;       ///< The fragment size in bytes; `0` by default.
  std::uint32_t fragments_per_block = 0;  ///< The fragments in a block; `0` by default.
  std::uint32_t inodes_per_group = 0;     ///< The inodes in a cylinder group; `0` by default.
  std::uint32_t fragments_per_group = 0;  ///< The fragments in a cylinder group; `0` by default.
  std::uint32_t inode_block = 0;          ///< The first inode block in a group, in fragments from the group's start; `0` by default.
  std::uint32_t group_offset = 0;         ///< The offset of a group's start per group, in fragments; `0` by default.
  std::uint32_t group_mask = 0;           ///< The mask the offset goes through; `0` by default.
};

/** @brief An inode, as far as the search needs it. */
struct Inode {
  std::uint16_t mode = 0;                           ///< The mode: the file's type in `kModeTypeMask`'s bits; `0` by default.
  std::uint16_t links = 0;                          ///< How many directory entries name it; `0` by default.
  std::uint64_t size = 0;                           ///< The size in bytes; `0` by default.
  std::array<std::uint32_t, kDirectBlocks> direct{};  ///< The fragments of the direct blocks; `0` for none, and by default.
  std::uint32_t flags = 0;                            ///< The flags, `kFastLinkFlag` among them; `0` by default.
  std::array<std::byte, kFastLinkBytesMax> fast_link{};  ///< The bytes a fast link's target is in; all `0` by default.
};

/** @brief A name found in a directory: the inode it goes by, and where its entry is. */
struct Entry {
  std::uint32_t number = 0;  ///< The inode's number; `0` by default.
  std::uint64_t place = 0;   ///< Where the entry starts, in bytes from the image's start, or from its block's start in `FindInBlock()`; `0` by default.
};

/** @brief Where a path leads: the inode, and the entry that named it. */
struct Reached {
  std::uint32_t number = 0;  ///< The inode's number; `0` by default.
  Inode inode{};             ///< The inode.
  std::uint64_t entry = 0;   ///< Where the entry that named it starts in the image; `0` for the root, which no entry names, and by default.
};

/** @brief The root partition of an image, opened to look files up in. */
class Volume {
public:
  /**
   * @brief A volume of an image, not yet opened.
   * @param image The image; it outlives the volume.
   */
  explicit Volume(ImageStorage &image) : m_Image(&image) {}

  /**
   * @brief Reads the label and the superblock.
   * @return `true` if the image has a `dlV3` label whose root partition holds
   *         a UFS with blocks of at most `kFileBlockBytesMax`; `false`
   *         otherwise.
   */
  [[nodiscard]] bool Open() {
    std::array<std::byte, kLabelBytes> label{};
    if (!m_Image->Read(0, label) || !HasMagic(label)) {
      return false;
    }
    const std::span<const std::byte> label_bytes{label};
    const std::size_t letter = std::to_integer<std::size_t>(At(label_bytes, kLabelRootPartitionPlace));
    const std::size_t index = letter - static_cast<std::size_t>(kFirstPartitionLetter);
    if (letter < static_cast<std::size_t>(kFirstPartitionLetter) || index >= kPartitionCount) {
      return false;
    }
    const std::size_t partition = kLabelPartitionsPlace + index * kPartitionBytes;
    const std::uint32_t base = LoadBigEndian<std::uint32_t>(label_bytes, partition + kPartitionBasePlace);
    const std::uint32_t sector_bytes = LoadBigEndian<std::uint32_t>(label_bytes, kLabelSectorBytesPlace);
    if (base == kPartitionUnused || sector_bytes == 0) {
      return false;
    }
    const std::uint64_t front = LoadBigEndian<std::uint16_t>(label_bytes, kLabelFrontPlace);
    m_Geometry.partition_start = (front + base) * sector_bytes;
    return ReadSuperblock();
  }

  /**
   * @brief Finds a file by its path from the root.
   * @param path The path; names between `'/'`, which may start with one.
   * @return The file's place, or nothing: see `FindNextFile()`.
   */
  [[nodiscard]] std::optional<FileExtent> Find(std::string_view path) {
    const std::optional<Reached> reached = Walk(path, true);
    if (!reached.has_value()) {
      return std::nullopt;
    }
    const Inode &file = reached->inode;
    const std::uint32_t first = At(std::span{file.direct}, 0);
    if ((file.mode & kModeTypeMask) != kModeRegular || file.size == 0 || file.size > m_Geometry.block_bytes || first == 0) {
      return std::nullopt;
    }
    return FileExtent{.offset = FragmentOffset(first), .size = file.size};
  }

  /**
   * @brief Makes a name lead to another file: see `PointNextName()`.
   * @param name_path The name's path.
   * @param target_path The other file's path, as the link is to hold it.
   * @return `true` once the name leads to the file; `false` otherwise.
   */
  [[nodiscard]] bool Point(std::string_view name_path, std::string_view target_path) {  // NOLINT(bugprone-easily-swappable-parameters): a name and the file it is to lead to, as `PointNextName()` has them
    const std::optional<Reached> target = Walk(target_path, true);
    const std::optional<Reached> name = Walk(name_path, false);
    if (!target.has_value() || !name.has_value() || (target->inode.mode & kModeTypeMask) != kModeRegular || name->entry == 0) {
      return false;
    }
    const std::uint16_t type = name->inode.mode & kModeTypeMask;
    if (type == kModeLink && (name->inode.flags & kFastLinkFlag) != 0) {
      return WriteFastLink(name->number, target_path);
    }
    return type == kModeRegular && Relink(*name, *target);
  }

private:
  /**
   * @brief Follows a path from the root.
   *
   * A symbolic link on the way is followed, and one at the end where
   * @p follow_last says so: an absolute target from the root, a relative one
   * from the directory the link is in.
   *
   * @param path The path; names between `'/'`, which may start with one.
   * @param follow_last Whether a link the path ends in is followed.
   * @return Where it leads; nothing if a name on it is not there, a name
   *         before the last is not a directory, more than `kLinksMax` links
   *         are on the way, a link's target cannot be read or makes the path
   *         longer than `kPathBytesMax`, or the image ends too soon.
   */
  [[nodiscard]] std::optional<Reached> Walk(std::string_view path, bool follow_last) {
    Reached root{.number = kRootInode};
    if (!ReadInode(kRootInode, root.inode)) {
      return std::nullopt;
    }
    Reached reached = root;
    // Each link joins its target with the rest into the buffer the rest is not in.
    std::array<PathText, 2> joined{};
    std::size_t links = 0;
    while (!path.empty()) {
      const std::size_t end = std::min(path.find(kPathSeparator), path.size());
      const std::string_view name = path.substr(0, end);
      path.remove_prefix(std::min(end + 1, path.size()));
      if (name.empty()) {
        continue;
      }
      const Reached parent = reached;
      const std::optional<Entry> entry = Lookup(parent.inode, name);
      if (!entry.has_value()) {
        return std::nullopt;
      }
      reached = Reached{.number = entry->number, .entry = entry->place};
      if (!ReadInode(entry->number, reached.inode)) {
        return std::nullopt;
      }
      const bool last = path.find_first_not_of(kPathSeparator) == std::string_view::npos;
      if ((reached.inode.mode & kModeTypeMask) != kModeLink || (last && !follow_last)) {
        continue;
      }
      std::array<char, kPathBytesMax> target_characters{};
      const std::optional<std::string_view> target = ReadLink(reached.inode, target_characters);
      ++links;
      PathText &next = At(std::span{joined}, links % joined.size());
      if (links > kLinksMax || !target.has_value() || !JoinPath(*target, path, next)) {
        return std::nullopt;
      }
      reached = target->starts_with(kPathSeparator) ? root : parent;
      path = next.View();
    }
    return reached;
  }

  /**
   * @brief Writes a fast link's target in its inode, the rest of the inode's
   *        target bytes zero, and its size.
   * @param number The link's inode.
   * @param target The target, at most `kFastLinkBytesMax` characters.
   * @return `true` once both are written; `false` if the target is longer or
   *         a write failed.
   */
  [[nodiscard]] bool WriteFastLink(std::uint32_t number, std::string_view target) {
    if (target.empty() || target.size() > kFastLinkBytesMax) {
      return false;
    }
    std::array<std::byte, kFastLinkBytesMax> characters{};
    std::ranges::transform(target, characters.begin(), [](char character) { return static_cast<std::byte>(character); });
    std::array<std::byte, sizeof(std::uint64_t)> size{};
    StoreBigEndian<std::uint64_t>(size, 0, target.size());
    const std::uint64_t inode = InodePlace(number);
    return m_Image->Write(inode + kFastLinkPlace, characters) && m_Image->Write(inode + kInodeSizePlace, size);
  }

  /**
   * @brief Makes a directory entry name another inode, and counts the
   *        entries of both anew.
   *
   * The target's count goes up before the entry changes and the old inode's
   * goes down after it, so a write that stops half way leaves a count too
   * high, which `fsck` mends, and never one too low.
   *
   * @param name The entry and the regular file it names now.
   * @param target The file it is to name.
   * @return `true` once it does; `false` if a count would leave its range or a
   *         write failed.
   */
  [[nodiscard]] bool Relink(const Reached &name, const Reached &target) {
    if (name.number == target.number) {
      return true;
    }
    if (name.inode.links == 0 || target.inode.links >= kLinksPerInodeMax) {
      return false;
    }
    std::array<std::byte, sizeof(std::uint32_t)> number{};
    StoreBigEndian<std::uint32_t>(number, 0, target.number);
    return WriteLinks(target, static_cast<std::uint16_t>(target.inode.links + 1U)) && m_Image->Write(name.entry, number) &&
           WriteLinks(name, static_cast<std::uint16_t>(name.inode.links - 1U));
  }

  /**
   * @brief Writes how many directory entries name an inode.
   * @param file The inode, as a walk reached it.
   * @param links The count.
   * @return `true` once it is written.
   */
  [[nodiscard]] bool WriteLinks(const Reached &file, std::uint16_t links) {
    std::array<std::byte, sizeof(std::uint16_t)> count{};
    StoreBigEndian<std::uint16_t>(count, 0, links);
    return m_Image->Write(InodePlace(file.number) + kInodeLinksPlace, count);
  }

  /**
   * @brief Whether a label starts with `kLabelMagic`.
   * @param label The label's bytes.
   * @return `true` if it does.
   */
  static bool HasMagic(std::span<const std::byte> label) {
    return Spell(label.first(kLabelMagic.size()), kLabelMagic);
  }

  /**
   * @brief Where a fragment is in the image.
   * @param fragment The fragment's number in the partition.
   * @return Its place in bytes from the image's start.
   */
  [[nodiscard]] std::uint64_t FragmentOffset(std::uint64_t fragment) const {
    return m_Geometry.partition_start + fragment * m_Geometry.fragment_bytes;
  }

  /**
   * @brief Reads the superblock and keeps what the search needs of it.
   * @return `true` if it is a UFS this can read; `false` otherwise.
   */
  [[nodiscard]] bool ReadSuperblock() {
    std::array<std::byte, kSuperblockBytes> superblock{};
    if (!m_Image->Read(m_Geometry.partition_start + kSuperblockOffset, superblock)) {
      return false;
    }
    const std::span<const std::byte> bytes{superblock};
    if (LoadBigEndian<std::uint32_t>(bytes, kSuperblockMagicPlace) != kUfsMagic) {
      return false;
    }
    m_Geometry.block_bytes = LoadBigEndian<std::uint32_t>(bytes, kSuperblockBlockBytesPlace);
    m_Geometry.fragment_bytes = LoadBigEndian<std::uint32_t>(bytes, kSuperblockFragmentBytesPlace);
    m_Geometry.fragments_per_block = LoadBigEndian<std::uint32_t>(bytes, kSuperblockFragmentsPerBlockPlace);
    m_Geometry.inodes_per_group = LoadBigEndian<std::uint32_t>(bytes, kSuperblockInodesPerGroupPlace);
    m_Geometry.fragments_per_group = LoadBigEndian<std::uint32_t>(bytes, kSuperblockFragmentsPerGroupPlace);
    m_Geometry.inode_block = LoadBigEndian<std::uint32_t>(bytes, kSuperblockInodeBlockPlace);
    m_Geometry.group_offset = LoadBigEndian<std::uint32_t>(bytes, kSuperblockGroupOffsetPlace);
    m_Geometry.group_mask = LoadBigEndian<std::uint32_t>(bytes, kSuperblockGroupMaskPlace);
    const Geometry &geometry = m_Geometry;
    const bool sane = geometry.block_bytes >= kInodeBytes && geometry.block_bytes <= kFileBlockBytesMax && geometry.fragment_bytes != 0 &&
                      geometry.block_bytes % geometry.fragment_bytes == 0 &&
                      geometry.fragments_per_block == geometry.block_bytes / geometry.fragment_bytes && geometry.inodes_per_group != 0;
    return sane && m_Block.Allocate(geometry.block_bytes);
  }

  /**
   * @brief Where an inode is in the image.
   * @param number The inode's number.
   * @return Its place in bytes from the image's start.
   */
  [[nodiscard]] std::uint64_t InodePlace(std::uint32_t number) const {
    const Geometry &geometry = m_Geometry;
    const std::uint32_t group = number / geometry.inodes_per_group;
    const std::uint32_t in_group = number % geometry.inodes_per_group;
    const std::uint32_t inodes_per_block = geometry.block_bytes / kInodeBytes;
    const std::uint64_t group_start =
        static_cast<std::uint64_t>(geometry.fragments_per_group) * group + static_cast<std::uint64_t>(geometry.group_offset) * (group & ~geometry.group_mask);
    const std::uint64_t block_fragment = group_start + geometry.inode_block + static_cast<std::uint64_t>(in_group / inodes_per_block) * geometry.fragments_per_block;
    return FragmentOffset(block_fragment) + static_cast<std::uint64_t>(in_group % inodes_per_block) * kInodeBytes;
  }

  /**
   * @brief Reads an inode.
   * @param number The inode's number.
   * @param inode Where it goes.
   * @return `true` once it is read; `false` if the image ends before it.
   */
  [[nodiscard]] bool ReadInode(std::uint32_t number, Inode &inode) {
    std::array<std::byte, kInodeBytes> raw{};
    if (!m_Image->Read(InodePlace(number), raw)) {
      return false;
    }
    const std::span<const std::byte> bytes{raw};
    inode.mode = LoadBigEndian<std::uint16_t>(bytes, kInodeModePlace);
    inode.links = LoadBigEndian<std::uint16_t>(bytes, kInodeLinksPlace);
    inode.size = LoadBigEndian<std::uint64_t>(bytes, kInodeSizePlace);
    for (std::size_t index = 0; index < kDirectBlocks; ++index) {
      At(std::span{inode.direct}, index) = LoadBigEndian<std::uint32_t>(bytes, kInodeDirectPlace + index * sizeof(std::uint32_t));
    }
    inode.flags = LoadBigEndian<std::uint32_t>(bytes, kInodeFlagsPlace);
    std::ranges::copy(bytes.subspan(kFastLinkPlace, kFastLinkBytesMax), inode.fast_link.begin());
    return true;
  }

  /**
   * @brief Reads a symbolic link's target.
   * @param link The link's inode.
   * @param out Where the target's characters go.
   * @return The target, in @p out; nothing if it is empty, longer than
   *         @p out, longer than its inode or its block holds, or the image
   *         ends before its block.
   */
  [[nodiscard]] std::optional<std::string_view> ReadLink(const Inode &link, std::span<char> out) {
    if (link.size == 0 || link.size > out.size()) {
      return std::nullopt;
    }
    const auto length = static_cast<std::size_t>(link.size);
    std::span<const std::byte> bytes;
    if ((link.flags & kFastLinkFlag) != 0) {
      if (length > kFastLinkBytesMax) {
        return std::nullopt;
      }
      bytes = std::span{link.fast_link}.first(length);
    } else {
      const std::uint32_t first = At(std::span{link.direct}, 0);
      if (first == 0 || length > m_Geometry.block_bytes) {
        return std::nullopt;
      }
      const std::span<std::byte> block = m_Block.Span().first(length);
      if (!m_Image->Read(FragmentOffset(first), block)) {
        return std::nullopt;
      }
      bytes = block;
    }
    std::ranges::transform(bytes, out.begin(), [](std::byte byte) { return static_cast<char>(std::to_integer<unsigned char>(byte)); });
    return std::string_view{out.data(), length};
  }

  /**
   * @brief Looks a name up in a directory.
   * @param directory The directory's inode.
   * @param name The name, at most `kNameBytesMax` characters.
   * @return The inode the name goes by and where its entry is; nothing if the
   *         inode is not a directory, the name is not in its direct blocks, or
   *         the image ends before them.
   */
  [[nodiscard]] std::optional<Entry> Lookup(const Inode &directory, std::string_view name) {
    if ((directory.mode & kModeTypeMask) != kModeDirectory || name.size() > kNameBytesMax) {
      return std::nullopt;
    }
    for (std::size_t index = 0; index < kDirectBlocks; ++index) {
      const std::uint64_t done = static_cast<std::uint64_t>(index) * m_Geometry.block_bytes;
      const std::uint32_t fragment = At(std::span{directory.direct}, index);
      if (done >= directory.size) {
        break;
      }
      if (fragment == 0) {
        continue;
      }
      const std::size_t length = static_cast<std::size_t>(std::min<std::uint64_t>(m_Geometry.block_bytes, directory.size - done));
      const std::span<std::byte> block = m_Block.Span().first(length);
      if (!m_Image->Read(FragmentOffset(fragment), block)) {
        return std::nullopt;
      }
      if (const std::optional<Entry> entry = FindInBlock(block, name)) {
        return Entry{.number = entry->number, .place = FragmentOffset(fragment) + entry->place};
      }
    }
    return std::nullopt;
  }

  /**
   * @brief Looks a name up in a directory's block.
   * @param block The block's bytes, or its first bytes where the directory ends.
   * @param name The name.
   * @return The inode the name goes by and where its entry is in the block,
   *         or nothing.
   */
  static std::optional<Entry> FindInBlock(std::span<const std::byte> block, std::string_view name) {
    std::size_t place = 0;
    while (place + kEntryHeaderBytes <= block.size()) {
      const std::uint32_t number = LoadBigEndian<std::uint32_t>(block, place);
      const std::size_t entry_bytes = LoadBigEndian<std::uint16_t>(block, place + kEntryLengthPlace);
      const std::size_t name_bytes = LoadBigEndian<std::uint16_t>(block, place + kEntryNameLengthPlace);
      if (entry_bytes < kEntryHeaderBytes || entry_bytes % kEntryAlignment != 0 || place + entry_bytes > block.size()) {
        return std::nullopt;
      }
      if (number != 0 && name_bytes == name.size() && kEntryHeaderBytes + name_bytes <= entry_bytes &&
          Spell(block.subspan(place + kEntryHeaderBytes, name_bytes), name)) {
        return Entry{.number = number, .place = place};
      }
      place += entry_bytes;
    }
    return std::nullopt;
  }

  ImageStorage *m_Image;  ///< The image, never `nullptr`; the volume's creator owns it.
  Geometry m_Geometry{};  ///< Where things lie; all `0` until `Open()` read them.
  HeapArray<std::byte> m_Block;  ///< One block of a directory; empty until `Open()`.
};

}  // namespace

std::optional<FileExtent> FindNextFile(ImageStorage &image, std::string_view path) {
  Volume volume{image};
  if (!volume.Open()) {
    return std::nullopt;
  }
  return volume.Find(path);
}

bool PointNextName(ImageStorage &image, std::string_view name_path, std::string_view target_path) {  // NOLINT(bugprone-easily-swappable-parameters): a name and what it is to lead to, as the header has them
  Volume volume{image};
  return volume.Open() && volume.Point(name_path, target_path);
}

}  // namespace prvsly::next
