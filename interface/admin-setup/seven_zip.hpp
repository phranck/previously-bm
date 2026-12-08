/**
 * @file seven_zip.hpp
 * @brief Where a system's disk and the NeXT's ROMs lie in its 7z archive, the headers read, and the ROMs unpacked.
 *
 * Each disk system comes as a 7z archive whose disk image is one file of a
 * solid block that the LZMA SDK's decoder unpacks on its own: one coder,
 * plain LZMA, from one packed stream. This reader takes exactly what those
 * archives hold (the features are listed on issue #139): the signature
 * header, the next header, encoded with LZMA or plain, the pack, unpack and
 * substream information, and the names of the files and which of them are
 * empty. Anything else is refused as `ArchiveReason::kUnsupported` rather
 * than guessed at. A block with other coders, such as the archives' BCJ2
 * block of Windows programs, is read past, as nothing of it is unpacked.
 *
 * The archives hold Previous's three ROMs beside the disk: the mirror's in a
 * block of their own ahead of the disk's, the published ones in the disk's
 * block ahead of the disk. `FindRoms()` finds them by their names, and
 * `UnpackRoms()` decodes their block from its start to the last ROM's end,
 * a few hundred kilobytes, in one go.
 *
 * Every count and size the archive gives is checked against fixed limits
 * and the archive's own size before it is used, so a broken or hostile
 * archive is a refusal and never a read outside a buffer. Pure apart from
 * the `ArchiveSource` it is given, so `seven_zip_test.cpp` tests it on the
 * host with the real archives' headers.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_SETUP_SEVEN_ZIP_HPP_
#define PRVSLY_INTERFACE_ADMIN_SETUP_SEVEN_ZIP_HPP_

#include "core/memory/heap_array.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly::admin {

/// The bytes of an LZMA coder's properties in a 7z archive: `5`, the literal and position bits in one byte and the dictionary's size in four.
inline constexpr std::size_t kLzmaPropsBytes = 5;

/// The most bytes a header may have, packed or unpacked: `16384`. The six archives' unpacked headers have `1072` to `1297` bytes.
inline constexpr std::size_t kHeaderBytesMax = 16384;

/// The most blocks ("folders") an archive may have: `16`. The archives have three to six.
inline constexpr std::size_t kFoldersMax = 16;

/// The most packed streams an archive may have: `32`. The archives have three to six.
inline constexpr std::size_t kPackStreamsMax = 32;

/// The most files an archive may hold, its folders counted: `64`. The archives hold nine to eleven.
inline constexpr std::size_t kFilesMax = 64;

/// The most coders a block may have: `4`, as many as the archives' BCJ2 block has.
inline constexpr std::size_t kCodersMax = 4;

/// The most input or output streams a block's coders may have together: `8`. The BCJ2 block has six inputs and four outputs.
inline constexpr std::size_t kCoderStreamsMax = 8;

/// How many ROMs an archive holds beside its disk: `3`.
inline constexpr std::size_t kArchiveRoms = 3;

/// The ROMs' names, as Previous names them and its archives hold them: the NeXT Computer's, the 68040 machines' and the Turbos'.
inline constexpr std::array<std::string_view, kArchiveRoms> kArchiveRomNames{"Rev_1.0_v41.BIN", "Rev_2.5_v66.BIN", "Rev_3.3_v74.BIN"};

/// The most bytes of their block decoded to reach the ROMs: `1048576`, 1 MiB. The three end at `327680` bytes in the mirror's block, and a little further in the published ones, behind a few text files.
inline constexpr std::uint64_t kRomBlockBytesMax = std::uint64_t{1024} * 1024;

/**
 * @brief The bytes of an archive, read at any offset.
 *
 * The Pi's admin reads the archive it fetched onto the card; the tests read
 * a file that holds only the parts of an archive the headers are in.
 */
class ArchiveSource {
public:
  ArchiveSource() = default;
  ArchiveSource(const ArchiveSource &) = delete;
  ArchiveSource &operator=(const ArchiveSource &) = delete;
  ArchiveSource(ArchiveSource &&) = delete;
  ArchiveSource &operator=(ArchiveSource &&) = delete;
  virtual ~ArchiveSource() = default;

  /**
   * @brief The archive's size.
   * @return Its bytes, any number.
   */
  [[nodiscard]] virtual std::uint64_t Bytes() const = 0;

  /**
   * @brief Reads bytes of the archive.
   * @param offset Where they start, from the archive's first byte.
   * @param into Where they go, all of it filled.
   * @return `true` once @p into holds the archive's bytes from @p offset;
   *         `false` if they cannot be read, also past the archive's end.
   */
  [[nodiscard]] virtual bool ReadAt(std::uint64_t offset, std::span<std::uint8_t> into) = 0;
};

/** @brief Where a disk lies in its archive, and what it must come out as. */
struct DiskInArchive {
  std::uint64_t pack_offset = 0; ///< Where its block's packed stream starts, from the archive's first byte; `0` by default.
  std::uint64_t pack_bytes = 0;  ///< The packed stream's bytes; `0` by default.
  std::uint64_t skip_bytes = 0;  ///< What the block unpacks to before the disk, the files ahead of it in the block; `0` by default.
  std::uint64_t disk_bytes = 0;  ///< The disk's bytes; `0` by default.
  std::uint32_t disk_crc = 0;    ///< The CRC-32 the archive names for the disk, as `SevenZipCrc()` computes it; `0` by default.
  /// The LZMA properties of the block's one coder, which `DiskUnpacker::Begin()` decodes with; all `0` by default.
  std::array<std::uint8_t, kLzmaPropsBytes> props{};
};

/** @brief What reading an archive's headers found. */
enum class ArchiveReason : std::uint8_t {
  kFound,        ///< The disk was found, and `ArchiveDisk::disk` says where.
  kUnreadable,   ///< The source could not be read where the headers say, or there was not the memory; the default.
  kNotSevenZip,  ///< The archive does not begin with 7z's signature or a version this reader knows.
  kBroken,       ///< A header's checksum, a count, a size or an offset is wrong.
  kUnsupported,  ///< The archive uses a feature this reader does not take, or the disk's block is not plain LZMA from one stream.
  kNoDisk,       ///< No file is a disk: none ends in `kDiskSuffix` and is as large as asked.
  kSeveralDisks, ///< More than one file is.
};

/** @brief The disk an archive holds, or why it holds none that can be unpacked. */
struct ArchiveDisk {
  ArchiveReason reason = ArchiveReason::kUnreadable; ///< What was found; `kUnreadable` by default.
  DiskInArchive disk{}; ///< Where the disk lies, once `reason` is `kFound`; all `0` otherwise.
};

/** @brief Where one ROM lies in its block's output. */
struct RomInArchive {
  std::string_view name{};     ///< Its name, one of `kArchiveRomNames`; empty by default.
  std::uint64_t skip_bytes = 0;  ///< What the block unpacks to before it; `0` by default.
  std::uint64_t bytes = 0;       ///< Its bytes; `0` by default.
  std::uint32_t crc = 0;         ///< The CRC-32 the archive names for it; `0` by default.
};

/** @brief The ROMs an archive holds, all in one block, or why they cannot be unpacked. */
struct ArchiveRoms {
  ArchiveReason reason = ArchiveReason::kUnreadable;  ///< `kFound` once the headers are read, also where they hold no ROM; why not otherwise. `kUnreadable` by default.
  std::uint64_t pack_offset = 0;   ///< Where their block's packed stream starts, from the archive's first byte; `0` by default.
  std::uint64_t pack_bytes = 0;    ///< The packed stream's bytes; `0` by default.
  std::uint64_t unpack_bytes = 0;  ///< What the block unpacks to up to the last ROM's end, at most `kRomBlockBytesMax`; `0` by default.
  std::array<std::uint8_t, kLzmaPropsBytes> props{};  ///< The LZMA properties of the block's one coder; all `0` by default.
  std::size_t count = 0;                                ///< The ROMs found, to `kArchiveRoms`; `0` by default.
  std::array<RomInArchive, kArchiveRoms> roms{};        ///< The first `count`, in the block's order; none by default.
};

/**
 * @brief The CRC-32 7z keeps of its headers and files, zlib's.
 * @param crc The CRC of the bytes before @p bytes; `0` for none.
 * @param bytes The bytes that follow, any number.
 * @return The CRC of all the bytes.
 */
[[nodiscard]] std::uint32_t SevenZipCrc(std::uint32_t crc, std::span<const std::uint8_t> bytes);

/**
 * @brief Finds an archive's disk: its one file whose name ends in `kDiskSuffix` and that has at least a number of bytes.
 * @param archive The archive.
 * @param smallest_bytes The least a disk has; the admin gives `kSmallestDiskBytes`, so the ROMs and text files beside the disk never count.
 * @return The disk, with `ArchiveReason::kFound`; or why there is none.
 */
[[nodiscard]] ArchiveDisk FindDisk(ArchiveSource &archive, std::uint64_t smallest_bytes);

/**
 * @brief Finds the ROMs an archive holds: its files whose names, without their folders, are one of `kArchiveRomNames`.
 * @param archive The archive.
 * @return The ROMs, with `ArchiveReason::kFound`, none where it holds none; `kUnsupported` where they lie in more than one
 *         block, their block is not plain LZMA from one stream, a CRC is not named, or they end past `kRomBlockBytesMax`;
 *         or why the headers cannot be read.
 */
[[nodiscard]] ArchiveRoms FindRoms(ArchiveSource &archive);

/**
 * @brief Decodes the ROMs' block from its start to the last ROM's end, and checks each ROM against its CRC.
 * @param archive The archive.
 * @param roms The ROMs, as `FindRoms()` found them, at least one.
 * @param block Where the block's bytes go, `roms.unpack_bytes` of them; allocated here. A ROM is its bytes from its `skip_bytes`.
 * @return `ArchiveReason::kFound` once every ROM is there with its CRC; `kBroken` where the stream does not decode or a
 *         CRC differs; `kUnreadable` where the archive cannot be read or there is not the memory.
 */
[[nodiscard]] ArchiveReason UnpackRoms(ArchiveSource &archive, const ArchiveRoms &roms, HeapArray<std::uint8_t> &block);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_SETUP_SEVEN_ZIP_HPP_
