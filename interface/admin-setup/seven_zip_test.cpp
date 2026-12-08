/**
 * @file seven_zip_test.cpp
 * @brief Host tests of finding a system's disk and the NeXT's ROMs in its 7z archive, and of unpacking the ROMs (`seven_zip.hpp`).
 *
 * The six systems' archives, as they were published and as the own mirror
 * holds them, are read through the parts of them that `testdata/` keeps, so
 * each test also shows that the disk and the ROMs are found from the headers alone. The expected places are what p7zip's `7z l -slt` lists for
 * the real archives; `testdata/README.md` says how they were taken. `small-roms.7z` holds stand-ins of the ROMs, which are
 * unpacked whole.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-setup/seven_zip.hpp"

#include "core/testing/check.hpp"
#include "interface/admin-disks/known_systems.hpp"
#include "interface/admin-setup/archive_files_test.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::admin::ArchiveDisk;
using prvsly::admin::ArchiveReason;
using prvsly::admin::ArchiveRoms;
using prvsly::admin::FindDisk;
using prvsly::admin::FindRoms;
using prvsly::admin::kArchiveRomNames;
using prvsly::admin::kArchiveRoms;
using prvsly::admin::UnpackRoms;
using prvsly::admin::kKnownSystems;
using prvsly::admin::kSmallestDiskBytes;
using prvsly::admin::kUnpackedBytes;
using prvsly::admin::test::kSignatureBytes;
using prvsly::admin::test::kSmallDiskBytes;
using prvsly::admin::test::kSmallDiskCrc;
using prvsly::admin::test::kSmallSkipBytes;
using prvsly::admin::test::kSmallSystem;
using prvsly::admin::test::ReadTestFile;
using prvsly::admin::test::TailArchive;
using prvsly::admin::test::WholeArchive;
using prvsly::test::Check;

/// The suffix of the files that keep a system's archive in part.
constexpr std::string_view kTailSuffix = ".7z-tail";

/// Where every system's disk block's packed stream starts: byte `32`, right after the signature header.
constexpr std::uint64_t kFirstPackOffset = 32;

/// The LZMA properties' first byte in every archive: `0x5D`, three literal context bits, no literal position bits, two position bits.
constexpr std::uint8_t kLzmaBitsByte = 0x5D;

/** @brief Where a system's disk lies, as p7zip lists it. */
struct ExpectedDisk {
  std::string_view identifier{}; ///< The system; empty by default.
  std::uint32_t crc = 0;         ///< The disk's CRC-32; `0` by default.
  std::uint64_t skip = 0;        ///< The block's bytes ahead of the disk; `0` by default.
  std::uint64_t packed = 0;      ///< The block's packed stream's bytes; `0` by default.
  std::uint8_t dictionary = 0;   ///< The last byte of the properties, the dictionary's size in units of 16 MiB: `1` or `4`; `0` by default.
  std::uint64_t offset = kFirstPackOffset;  ///< Where the disk's block's packed stream starts; `kFirstPackOffset` by default, for a disk in block 0.
};

/// The six systems' disks.
constexpr std::array<ExpectedDisk, kKnownSystems.size()> kExpected{{
    {.identifier = "nextstep-2.2", .crc = 0xABA4AA57, .skip = 328385, .packed = 21712073, .dictionary = 1},
    {.identifier = "nextstep-3.0", .crc = 0x3EC5DB59, .skip = 328588, .packed = 23753177, .dictionary = 1},
    {.identifier = "nextstep-3.2", .crc = 0x97A6AF19, .skip = 328601, .packed = 37412950, .dictionary = 1},
    {.identifier = "nextstep-3.3", .crc = 0x9DA17D22, .skip = 327680, .packed = 58787832, .dictionary = 4},
    {.identifier = "openstep-4.0", .crc = 0x1C576E3F, .skip = 328601, .packed = 72810878, .dictionary = 1},
    {.identifier = "openstep-4.2", .crc = 0x8AD8A7F2, .skip = 580917, .packed = 73262706, .dictionary = 1},
}};

/// Where the props' last byte lies, the dictionary size's highest: `4`.
constexpr std::size_t kDictionaryByteAt = 4;

/// The suffix of the files that keep the own mirror's archive of a system in part.
constexpr std::string_view kMirrorTailSuffix = "-mirror.7z-tail";

/// Where the disk's block starts in every archive of the own mirror: byte `74220`, after the signature header and block 0, which holds the three ROMs in `74188` packed bytes.
constexpr std::uint64_t kMirrorDiskPackOffset = kFirstPackOffset + 74188;

/// The disks of the own mirror's archives: the same disks, each alone in block 1, so nothing is skipped ahead of it, all packed with a dictionary of 64 MiB.
constexpr std::array<ExpectedDisk, kKnownSystems.size()> kExpectedMirror{{
    {.identifier = "nextstep-2.2", .crc = 0xABA4AA57, .skip = 0, .packed = 20955622, .dictionary = 4, .offset = kMirrorDiskPackOffset},
    {.identifier = "nextstep-3.0", .crc = 0x3EC5DB59, .skip = 0, .packed = 23019233, .dictionary = 4, .offset = kMirrorDiskPackOffset},
    {.identifier = "nextstep-3.2", .crc = 0x97A6AF19, .skip = 0, .packed = 36613912, .dictionary = 4, .offset = kMirrorDiskPackOffset},
    {.identifier = "nextstep-3.3", .crc = 0x9DA17D22, .skip = 0, .packed = 58359703, .dictionary = 4, .offset = kMirrorDiskPackOffset},
    {.identifier = "openstep-4.0", .crc = 0x1C576E3F, .skip = 0, .packed = 62422034, .dictionary = 4, .offset = kMirrorDiskPackOffset},
    {.identifier = "openstep-4.2", .crc = 0x8AD8A7F2, .skip = 0, .packed = 62380313, .dictionary = 4, .offset = kMirrorDiskPackOffset},
}};

/**
 * @brief Checks that a system's disk is found in an archive where p7zip lists it.
 * @param found What `FindDisk()` found.
 * @param expected Where p7zip lists it.
 * @param name What the checks report under.
 */
void CheckDisk(const ArchiveDisk &found, const ExpectedDisk &expected, const char *name) {
  const auto &disk = found.disk;
  Check(found.reason == ArchiveReason::kFound, name, "the disk is found");
  Check(disk.disk_bytes == kUnpackedBytes, name, "the disk has the unpacked size");
  Check(disk.disk_crc == expected.crc, name, "the disk's CRC is p7zip's");
  Check(disk.skip_bytes == expected.skip, name, "the files ahead of the disk are skipped");
  Check(disk.pack_offset == expected.offset, name, "the packed stream starts where p7zip's sizes put it");
  Check(disk.pack_bytes == expected.packed, name, "the packed stream has p7zip's size");
  Check(disk.props.front() == kLzmaBitsByte && disk.props.at(kDictionaryByteAt) == expected.dictionary, name, "the block's LZMA properties are read");
}

/**
 * @brief Each system's disk is found where p7zip lists it.
 */
void TestSystems() {
  for (std::size_t index = 0; index < kKnownSystems.size(); ++index) {
    const auto &system = kKnownSystems.at(index);
    const ExpectedDisk &expected = kExpected.at(index);
    const std::string name{system.identifier};
    TailArchive archive{ReadTestFile(name + std::string{kTailSuffix}), system.archive_bytes};
    Check(system.identifier == expected.identifier, name.c_str(), "the table lists the systems in their order");
    CheckDisk(FindDisk(archive, kSmallestDiskBytes), expected, name.c_str());
  }
}

/**
 * @brief Each system's disk is found in the own mirror's archive where p7zip lists it.
 */
void TestMirrorSystems() {
  for (std::size_t index = 0; index < kKnownSystems.size(); ++index) {
    const auto &system = kKnownSystems.at(index);
    const ExpectedDisk &expected = kExpectedMirror.at(index);
    const std::string name = std::string{system.identifier} + " mirror";
    TailArchive archive{ReadTestFile(std::string{system.identifier} + std::string{kMirrorTailSuffix}), system.mirror_bytes};
    Check(system.identifier == expected.identifier, name.c_str(), "the table lists the systems in their order");
    CheckDisk(FindDisk(archive, kSmallestDiskBytes), expected, name.c_str());
  }
}

/**
 * @brief An archive whose only large enough file is too small for the size asked is without a disk.
 */
void TestTooSmall() {
  const auto &system = kKnownSystems.front();
  TailArchive archive{ReadTestFile(std::string{system.identifier} + std::string{kTailSuffix}), system.archive_bytes};
  Check(FindDisk(archive, kUnpackedBytes + 1).reason == ArchiveReason::kNoDisk, "too small", "no file is a disk of more bytes than it has");
}

/**
 * @brief An archive with two files that are disks is refused.
 */
void TestTwoDisks() {
  WholeArchive archive{ReadTestFile("two-disks.7z")};
  Check(FindDisk(archive, 1).reason == ArchiveReason::kSeveralDisks, "two disks", "two files ending in .dd are refused");
}

/**
 * @brief A changed byte of the packed next header fails its CRC.
 */
void TestBrokenNextHeader() {
  const auto &system = kKnownSystems.back();
  TailArchive archive{ReadTestFile(std::string{system.identifier} + std::string{kTailSuffix}), system.archive_bytes};
  // The next header is the archive's last part, so the last kept byte is one of it.
  archive.Kept().back() ^= 1U;
  Check(FindDisk(archive, kSmallestDiskBytes).reason == ArchiveReason::kBroken, "broken header", "a changed header byte is broken");
}

/**
 * @brief A file that does not begin with 7z's signature is refused as no archive.
 */
void TestNotSevenZip() {
  const auto &system = kKnownSystems.back();
  TailArchive archive{ReadTestFile(std::string{system.identifier} + std::string{kTailSuffix}), system.archive_bytes};
  archive.Kept().front() ^= 1U;
  Check(FindDisk(archive, kSmallestDiskBytes).reason == ArchiveReason::kNotSevenZip, "not 7z", "a changed signature is no archive");
}

/**
 * @brief An archive cut short of where its headers lie is broken, not read past its end.
 */
void TestTruncated() {
  const auto &system = kKnownSystems.back();
  TailArchive whole{ReadTestFile(std::string{system.identifier} + std::string{kTailSuffix}), system.archive_bytes};
  WholeArchive start{std::vector<std::uint8_t>(whole.Kept().begin(), whole.Kept().begin() + kSignatureBytes)};
  Check(FindDisk(start, kSmallestDiskBytes).reason == ArchiveReason::kBroken, "truncated", "an archive ending before its header is broken");
  WholeArchive empty{{}};
  Check(FindDisk(empty, kSmallestDiskBytes).reason == ArchiveReason::kNotSevenZip, "truncated", "an empty file is no archive");
}

/**
 * @brief A small archive with a plain header names its disk too.
 */
void TestSmallArchive() {
  WholeArchive archive{ReadTestFile(kSmallSystem)};
  const ArchiveDisk found = FindDisk(archive, 1);
  Check(found.reason == ArchiveReason::kFound, "small archive", "the disk is found");
  Check(found.disk.skip_bytes == kSmallSkipBytes && found.disk.disk_bytes == kSmallDiskBytes, "small archive", "the disk follows the two text files");
  Check(found.disk.disk_crc == kSmallDiskCrc, "small archive", "the disk's CRC is p7zip's");
}

/// The bytes of a header, or of an archive, as a test builds them.
using Bytes = std::vector<std::uint8_t>;

/// How every 7z archive begins, as `DOC/7zFormat.txt` gives it.
constexpr std::array<std::uint8_t, 6> kSevenZipSignature{'7', 'z', 0xBC, 0xAF, 0x27, 0x1C};
/// Where the signature header holds the start header's CRC: byte `8`, after the signature and the version. The start header follows it: the next header's offset, its size and its CRC.
constexpr std::size_t kStartCrcAt = 8;
/// The bytes of a CRC: `4`.
constexpr std::size_t kWordBytes = 4;
/// The bytes of a 64-bit word: `8`, also the most bytes that follow a number's first.
constexpr std::size_t kLongBytes = 8;
/// The bits of a byte: `8`.
constexpr unsigned kBitsPerByte = 8;
/// The bits a number's byte gives its value: `7`, as each extra byte takes one high bit of the first.
constexpr unsigned kNumberBitsPerByte = 7;
/// Every bit of a byte: `0xFF`, also the first byte of a number that eight whole bytes follow.
constexpr std::uint8_t kAllBits = 0xFF;
/// The highest bit of a byte, the first file's bit in a bit field: `0x80`.
constexpr std::uint8_t kHighBit = 0x80;
/// The bytes of one character of a name, UTF-16 little-endian: `2`, also the bytes of the `0` that ends a name.
constexpr std::size_t kNameUnitBytes = 2;

/// The identifier that ends a list of properties.
constexpr std::uint8_t kEnd = 0x00;
/// The plain header.
constexpr std::uint8_t kHeader = 0x01;
/// The archive's own properties, which the reader refuses.
constexpr std::uint8_t kArchiveProperties = 0x02;
/// The main streams.
constexpr std::uint8_t kMainStreams = 0x04;
/// The files.
constexpr std::uint8_t kFilesInfo = 0x05;
/// The packed streams' place and sizes.
constexpr std::uint8_t kPackInfo = 0x06;
/// The blocks.
constexpr std::uint8_t kUnpackInfo = 0x07;
/// The files' streams in the blocks.
constexpr std::uint8_t kSubStreamsInfo = 0x08;
/// A list of sizes.
constexpr std::uint8_t kSize = 0x09;
/// A list of CRCs.
constexpr std::uint8_t kCrc = 0x0A;
/// The list of blocks.
constexpr std::uint8_t kFolder = 0x0B;
/// The sizes of the blocks' outputs.
constexpr std::uint8_t kCodersUnpackSize = 0x0C;
/// How many files each block holds.
constexpr std::uint8_t kNumUnpackStream = 0x0D;
/// Which files have no bytes.
constexpr std::uint8_t kEmptyStream = 0x0E;
/// The files' names.
constexpr std::uint8_t kName = 0x11;
/// A header packed into a stream of its own.
constexpr std::uint8_t kEncodedHeader = 0x17;
/// The byte that says a list follows inline: `0`.
constexpr std::uint8_t kInline = 0;
/// A byte in place of `kInline` that names another stream, which the reader refuses: `1`.
constexpr std::uint8_t kExternal = 1;

/// The flags of the LZMA coder: a three-byte identifier, then properties.
constexpr std::uint8_t kLzmaFlags = 0x23;
/// The LZMA coder's identifier.
constexpr std::array<std::uint8_t, 3> kLzmaId{0x03, 0x01, 0x01};
/// LZMA properties as the small archive has them: `0x5D`, then a dictionary of 4 KiB.
constexpr std::array<std::uint8_t, prvsly::admin::kLzmaPropsBytes> kLzmaProps{0x5D, 0x00, 0x10, 0x00, 0x00};
/// The flags of the copy coder: a one-byte identifier, one stream in and one out.
constexpr std::uint8_t kCopyFlags = 0x01;
/// The flags of a copy coder that names its streams: a one-byte identifier and the bit for more than one stream.
constexpr std::uint8_t kComplexCopyFlags = 0x11;
/// The flags of a coder with the bit for alternative methods set, which the reader refuses.
constexpr std::uint8_t kAlternativeFlags = 0x81;
/// The copy coder's identifier.
constexpr std::uint8_t kCopyId = 0x00;

/// The packed bytes of an archive a test builds: `16`. Nothing unpacks them, as finding the disk reads the headers alone.
constexpr std::uint64_t kPackedBytes = 16;
/// The bytes of each of two packed streams that share `kPackedBytes`: `8`.
constexpr std::uint64_t kHalfPackedBytes = 8;
/// The bytes a built archive's block unpacks to, its disk: `64`.
constexpr std::uint64_t kBlockBytes = 64;
/// The CRC a built archive names for its block.
constexpr std::uint32_t kBlockCrc = 0x1234ABCD;
/// Two of something: packed streams, blocks, files, or a coder's streams.
constexpr std::uint8_t kPair = 2;
/// Three of something: a coder's input streams.
constexpr std::uint8_t kTriple = 3;
/// An offset or size past any archive's end, which also takes a number's longest encoding.
constexpr std::uint64_t kBeyondAnyArchive = std::numeric_limits<std::uint64_t>::max();
/// The size a test gives an archive of which only the signature header and the next header are kept: `4096` bytes.
constexpr std::uint64_t kTailArchiveBytes = 4096;
/// The least a disk has in the tests of built archives: `1` byte, so every file named as a disk counts.
constexpr std::uint64_t kLeastDiskBytes = 1;
/// Where the small archive's packed header starts: byte `654`, `32` after the position `622` its next header names.
constexpr std::size_t kSmallPackedHeaderAt = 654;
/// Which byte of the small archive's packed header a test changes: its ninth, inside the LZMA stream.
constexpr std::size_t kChangedHeaderByte = 8;

/**
 * @brief Joins pieces of a header.
 * @param parts The pieces, in order.
 * @return Their bytes, one after another.
 */
Bytes Join(std::initializer_list<Bytes> parts) {
  Bytes joined;
  for (const Bytes &part : parts) {
    joined.insert(joined.end(), part.begin(), part.end());
  }
  return joined;
}

/**
 * @brief A number in 7z's encoding: as many bytes follow the first as it has high bits set, least significant first, and the first's remaining bits are the highest.
 * @param value The number, any.
 * @return Its bytes, the fewest that hold it.
 */
Bytes Number(std::uint64_t value) {
  Bytes bytes;
  std::size_t extra = 0;
  while (extra < kLongBytes && value >= (std::uint64_t{1} << (kNumberBitsPerByte * (extra + 1)))) {
    ++extra;
  }
  const auto marks = static_cast<std::uint8_t>(kAllBits << (kBitsPerByte - extra));
  bytes.push_back(extra == kLongBytes ? kAllBits : static_cast<std::uint8_t>(marks | (value >> (kBitsPerByte * extra))));
  for (std::size_t index = 0; index < extra; ++index) {
    bytes.push_back(static_cast<std::uint8_t>(value >> (kBitsPerByte * index)));
  }
  return bytes;
}

/**
 * @brief A little-endian word.
 * @tparam kWidth Its bytes: `kWordBytes` or `kLongBytes`.
 * @param value The word.
 * @return Its bytes, least significant first.
 */
template <std::size_t kWidth>
Bytes LittleEndian(std::uint64_t value) {
  Bytes bytes;
  for (std::size_t index = 0; index < kWidth; ++index) {
    bytes.push_back(static_cast<std::uint8_t>(value >> (kBitsPerByte * index)));
  }
  return bytes;
}

/**
 * @brief A CRC as a header lists it.
 * @param crc The CRC.
 * @return Its four bytes.
 */
Bytes Word(std::uint32_t crc) { return LittleEndian<kWordBytes>(crc); }

/**
 * @brief A signature header that points to a next header, its start header's CRC computed.
 * @param next_offset Where the next header starts, from the signature header's end.
 * @param next_bytes The next header's size.
 * @param next_crc The next header's CRC.
 * @return The signature header's `kSignatureBytes` bytes.
 */
Bytes SignatureHeader(std::uint64_t next_offset, std::uint64_t next_bytes, std::uint32_t next_crc) {
  Bytes header(kSevenZipSignature.begin(), kSevenZipSignature.end());
  header.resize(kStartCrcAt);
  const Bytes start = Join({LittleEndian<kLongBytes>(next_offset), LittleEndian<kLongBytes>(next_bytes), Word(next_crc)});
  return Join({header, Word(prvsly::admin::SevenZipCrc(0, start)), start});
}

/**
 * @brief A whole archive: the signature header, the packed streams, and the next header.
 * @param packed The packed streams' bytes.
 * @param next The next header.
 * @return The archive's bytes.
 */
Bytes Sealed(const Bytes &packed, const Bytes &next) {
  return Join({SignatureHeader(packed.size(), next.size(), prvsly::admin::SevenZipCrc(0, next)), packed, next});
}

/**
 * @brief The names of files, as `kName` lists them.
 * @param names The names, in the files' order.
 * @return The property: its identifier, its size, `kInline`, and each name in UTF-16 with its ending `0`.
 */
Bytes Names(std::initializer_list<std::string_view> names) {
  Bytes property{kInline};
  for (const std::string_view name : names) {
    for (const char letter : name) {
      property.push_back(static_cast<std::uint8_t>(letter));
      property.push_back(0);
    }
    property.insert(property.end(), kNameUnitBytes, 0);
  }
  return Join({{kName}, Number(property.size()), property});
}

/**
 * @brief A block of one LZMA coder, one stream in and one out, with its properties.
 * @return The block's bytes as `kFolder` lists it.
 */
Bytes LzmaFolder() { return Join({{1, kLzmaFlags}, Bytes(kLzmaId.begin(), kLzmaId.end()), {prvsly::admin::kLzmaPropsBytes}, Bytes(kLzmaProps.begin(), kLzmaProps.end())}); }

/**
 * @brief A block of one copy coder, which is not the plain LZMA a disk's block must be.
 * @return The block's bytes as `kFolder` lists it.
 */
Bytes CopyFolder() { return {1, kCopyFlags, kCopyId}; }

/**
 * @brief The blocks of a header: their coders, their outputs' sizes, and the rest of the list.
 * @param count The blocks.
 * @param folders Their coders, one block after another.
 * @param sizes Their outputs' sizes.
 * @param rest What follows the sizes before the list's `kEnd`: their CRCs, or nothing.
 * @return The list, from `kUnpackInfo` to its `kEnd`.
 */
Bytes UnpackInfo(std::uint8_t count, const Bytes &folders, const Bytes &sizes, const Bytes &rest) {
  return Join({{kUnpackInfo, kFolder, count, kInline}, folders, {kCodersUnpackSize}, sizes, rest, {kEnd}});
}

/**
 * @brief The packed streams of a header: they start right after the signature header.
 * @param count The streams.
 * @param sizes Their sizes.
 * @return The list, from `kPackInfo` to its `kEnd`.
 */
Bytes PackInfo(std::uint8_t count, const Bytes &sizes) { return Join({{kPackInfo, 0, count, kSize}, sizes, {kEnd}}); }

/** @brief The parts of a plain header a test builds, each a whole list; as they start, an archive whose one file is its disk. */
struct Layout {
  Bytes properties{};                                                                      ///< What precedes the main streams; none by default.
  Bytes pack_info = PackInfo(1, Number(kPackedBytes));                                     ///< The packed streams; one of `kPackedBytes` by default.
  Bytes unpack_info = UnpackInfo(1, LzmaFolder(), Number(kBlockBytes), Join({{kCrc, 1}, Word(kBlockCrc)}));  ///< The blocks; one LZMA block with its CRC by default.
  Bytes sub_streams{};                                                                     ///< What follows the blocks in the main streams; none, one file a block, by default.
  Bytes files = Join({{kFilesInfo, 1}, Names({"system.dd"}), {kEnd}});                     ///< The files; the disk alone by default.
};

/**
 * @brief The plain header of a layout.
 * @param layout The parts.
 * @return The header, from `kHeader` to its `kEnd`.
 */
Bytes PlainHeader(const Layout &layout) {
  return Join({{kHeader}, layout.properties, {kMainStreams}, layout.pack_info, layout.unpack_info, layout.sub_streams, {kEnd}, layout.files, {kEnd}});
}

/**
 * @brief Finds the disk in an archive held in memory.
 * @param bytes The archive.
 * @return What `FindDisk()` finds.
 */
ArchiveDisk FindIn(const Bytes &bytes) {
  WholeArchive archive{bytes};
  return FindDisk(archive, kLeastDiskBytes);
}

/**
 * @brief Why an archive with a plain header of a layout holds a disk or not.
 * @param layout The header's parts.
 * @return The reason `FindDisk()` gives.
 */
ArchiveReason ReasonOf(const Layout &layout) { return FindIn(Sealed(Bytes(kPackedBytes), PlainHeader(layout))).reason; }

/**
 * @brief An archive built in the tests' own layout names its disk, also with CRC lists in their other forms; this is what each refusal below departs from.
 */
void TestBuiltArchive() {
  const ArchiveDisk found = FindIn(Sealed(Bytes(kPackedBytes), PlainHeader(Layout{})));
  Check(found.reason == ArchiveReason::kFound && found.disk.disk_bytes == kBlockBytes && found.disk.disk_crc == kBlockCrc, "built archive", "the disk is found");
  Check(found.disk.pack_offset == kSignatureBytes && found.disk.pack_bytes == kPackedBytes, "built archive", "its packed stream follows the signature header");
  Layout listed;
  listed.unpack_info = UnpackInfo(1, LzmaFolder(), Number(kBlockBytes), Join({{kCrc, 0, kHighBit}, Word(kBlockCrc)}));
  Check(ReasonOf(listed) == ArchiveReason::kFound, "built archive", "a CRC named by a bit field is taken");
  Layout packed_crc;
  packed_crc.pack_info = Join({{kPackInfo, 0, 1, kSize}, Number(kPackedBytes), {kCrc, 1}, Word(kBlockCrc), {kEnd}});
  Check(ReasonOf(packed_crc) == ArchiveReason::kFound, "built archive", "the packed streams' CRCs are read past");
  Layout without_sizes;
  without_sizes.sub_streams = {kSubStreamsInfo, kEnd};
  Check(ReasonOf(without_sizes) == ArchiveReason::kFound, "built archive", "substream information without sizes gives each block one file");
}

/**
 * @brief A disk in the second block lies after the first block's packed stream.
 */
void TestDiskInSecondBlock() {
  Layout layout;
  layout.pack_info = PackInfo(kPair, Join({Number(kHalfPackedBytes), Number(kHalfPackedBytes)}));
  layout.unpack_info = UnpackInfo(kPair, Join({CopyFolder(), LzmaFolder()}), Join({Number(kBlockBytes), Number(kBlockBytes)}), Join({{kCrc, 1}, Word(kBlockCrc), Word(kBlockCrc)}));
  layout.files = Join({{kFilesInfo, kPair}, Names({"readme.txt", "system.dd"}), {kEnd}});
  const ArchiveDisk found = FindIn(Sealed(Bytes(kPackedBytes), PlainHeader(layout)));
  Check(found.reason == ArchiveReason::kFound && found.disk.pack_offset == kSignatureBytes + kHalfPackedBytes, "second block", "the disk's packed stream follows the first block's");
  layout.pack_info = PackInfo(kPair, Join({Number(kBeyondAnyArchive), Number(kHalfPackedBytes)}));
  Check(ReasonOf(layout) == ArchiveReason::kBroken, "second block", "a first packed stream past the archive's end is broken");
}

/**
 * @brief The packed streams' list refuses what it cannot take.
 */
void TestPackInfoRefusals() {
  Layout many;
  many.pack_info = {kPackInfo, 0, prvsly::admin::kPackStreamsMax + 1, kEnd};
  Check(ReasonOf(many) == ArchiveReason::kUnsupported, "pack info", "more packed streams than the reader holds are unsupported");
  Layout unknown;
  unknown.pack_info = {kPackInfo, 0, 1, kName, kEnd};
  Check(ReasonOf(unknown) == ArchiveReason::kBroken, "pack info", "a property the list does not have is broken");
  Layout uncounted;
  uncounted.pack_info = PackInfo(kPair, Join({Number(kHalfPackedBytes), Number(kHalfPackedBytes)}));
  Check(ReasonOf(uncounted) == ArchiveReason::kBroken, "pack info", "more packed streams than the blocks read are broken");
  Layout far;
  far.pack_info = Join({{kPackInfo}, Number(kBeyondAnyArchive), {1, kSize}, Number(kPackedBytes), {kEnd}});
  Check(ReasonOf(far) == ArchiveReason::kBroken, "pack info", "packed streams past the archive's end are broken");
}

/**
 * @brief Why an archive whose one block has coders of its own holds a disk or not.
 * @param coders The block's coders, from their count.
 * @return The reason `FindDisk()` gives.
 */
ArchiveReason ReasonOfCoders(const Bytes &coders) {
  Layout layout;
  layout.unpack_info = UnpackInfo(1, coders, Number(kBlockBytes), {});
  return ReasonOf(layout);
}

/**
 * @brief A block's coders are refused where the reader cannot take them or they do not connect.
 */
void TestFolderRefusals() {
  Check(ReasonOfCoders({0}) == ArchiveReason::kUnsupported, "folder", "a block without coders is unsupported");
  Check(ReasonOfCoders({prvsly::admin::kCodersMax + 1}) == ArchiveReason::kUnsupported, "folder", "a block of more coders than the reader holds is unsupported");
  Check(ReasonOfCoders({1, kAlternativeFlags, kCopyId}) == ArchiveReason::kUnsupported, "folder", "a coder with alternative methods is unsupported");
  Check(ReasonOfCoders({1, kComplexCopyFlags, kCopyId, prvsly::admin::kCoderStreamsMax + 1, 1}) == ArchiveReason::kUnsupported, "folder",
        "a coder of more streams than the reader holds is unsupported");
  Check(ReasonOfCoders({1, kComplexCopyFlags, kCopyId, 1, kPair}) == ArchiveReason::kBroken, "folder", "more outputs than inputs to bind them to are broken");
  Check(ReasonOfCoders({1, kComplexCopyFlags, kCopyId, kPair, kPair, kPair, 0}) == ArchiveReason::kBroken, "folder", "a bind to an input the block lacks is broken");
  Check(ReasonOfCoders({1, kComplexCopyFlags, kCopyId, kTriple, 1, 0, 1, kTriple}) == ArchiveReason::kBroken, "folder", "a packed stream for an input the block lacks is broken");
  Check(ReasonOfCoders(LzmaFolder()) == ArchiveReason::kUnsupported, "folder", "a disk whose block names no CRC is unsupported");
}

/**
 * @brief The blocks' list refuses what it cannot take.
 */
void TestUnpackInfoRefusals() {
  Layout no_folders;
  no_folders.unpack_info = {kUnpackInfo, kSize, kEnd};
  Check(ReasonOf(no_folders) == ArchiveReason::kBroken, "unpack info", "a list that does not begin with its blocks is broken");
  Layout many;
  many.unpack_info = {kUnpackInfo, kFolder, prvsly::admin::kFoldersMax + 1, kInline, kEnd};
  Check(ReasonOf(many) == ArchiveReason::kUnsupported, "unpack info", "more blocks than the reader holds are unsupported");
  Layout external;
  external.unpack_info = {kUnpackInfo, kFolder, 1, kExternal, kEnd};
  Check(ReasonOf(external) == ArchiveReason::kUnsupported, "unpack info", "blocks kept in another stream are unsupported");
  Layout no_sizes;
  no_sizes.unpack_info = Join({{kUnpackInfo, kFolder, 1, kInline}, LzmaFolder(), {kCrc, kEnd}});
  Check(ReasonOf(no_sizes) == ArchiveReason::kBroken, "unpack info", "blocks without their outputs' sizes are broken");
  Layout unknown;
  unknown.unpack_info = UnpackInfo(1, LzmaFolder(), Number(kBlockBytes), {kSize});
  Check(ReasonOf(unknown) == ArchiveReason::kBroken, "unpack info", "a property the list does not have is broken");
}

/**
 * @brief The files' streams in the blocks are refused where they do not add up.
 */
void TestSubStreamRefusals() {
  Layout unsized;
  unsized.sub_streams = {kSubStreamsInfo, kNumUnpackStream, kPair, kEnd};
  Check(ReasonOf(unsized) == ArchiveReason::kBroken, "substreams", "a block of two files without their sizes is broken");
  Layout many;
  many.sub_streams = {kSubStreamsInfo, kNumUnpackStream, prvsly::admin::kFilesMax + 1, kEnd};
  Check(ReasonOf(many) == ArchiveReason::kUnsupported, "substreams", "more files than the reader holds are unsupported");
  Layout oversized;
  oversized.sub_streams = Join({{kSubStreamsInfo, kNumUnpackStream, kPair, kSize}, Number(kBlockBytes + 1), {kEnd}});
  Check(ReasonOf(oversized) == ArchiveReason::kBroken, "substreams", "files larger than their block are broken");
  Layout unknown;
  unknown.sub_streams = {kSubStreamsInfo, kFolder};
  Check(ReasonOf(unknown) == ArchiveReason::kBroken, "substreams", "a property the list does not have is broken");
  Layout empty_block;
  empty_block.sub_streams = {kSubStreamsInfo, kNumUnpackStream, 0, kSize, kEnd};
  Check(ReasonOf(empty_block) == ArchiveReason::kBroken, "substreams", "a file without a stream to hold it is broken");
  Layout stray;
  stray.sub_streams = {kName};
  Check(ReasonOf(stray) == ArchiveReason::kBroken, "substreams", "a property the main streams do not have is broken");
}

/**
 * @brief The files' list and the plain header refuse what they cannot take.
 */
void TestFileRefusals() {
  Layout many;
  many.files = {kFilesInfo, prvsly::admin::kFilesMax + 1, kEnd};
  Check(ReasonOf(many) == ArchiveReason::kUnsupported, "files", "more files than the reader holds are unsupported");
  Layout external;
  external.files = {kFilesInfo, 1, kName, 1, kExternal, kEnd};
  Check(ReasonOf(external) == ArchiveReason::kUnsupported, "files", "names kept in another stream are unsupported");
  Layout cut;
  cut.files = {kFilesInfo, 1, kName, kPair, kInline, 's', kEnd};
  Check(ReasonOf(cut) == ArchiveReason::kBroken, "files", "a name cut short is broken");
  Layout all_empty;
  all_empty.files = Join({{kFilesInfo, 1, kEmptyStream, 1, kHighBit}, Names({"system.dd"}), {kEnd}});
  Check(ReasonOf(all_empty) == ArchiveReason::kBroken, "files", "a stream that no file has is broken");
  Layout properties;
  properties.properties = {kArchiveProperties};
  Check(ReasonOf(properties) == ArchiveReason::kUnsupported, "header", "an archive's own properties are unsupported");
  Layout unknown;
  unknown.properties = {kFolder};
  Check(ReasonOf(unknown) == ArchiveReason::kBroken, "header", "a property the header does not have is broken");
}

/**
 * @brief The signature header and the next header are refused where they say nothing or more than the reader takes.
 */
void TestNextHeaderRefusals() {
  Check(FindIn(SignatureHeader(0, 0, 0)).reason == ArchiveReason::kNoDisk, "next header", "an archive without a next header holds no disk");
  Bytes changed = SignatureHeader(0, 0, 0);
  changed.at(kStartCrcAt) ^= 1U;
  Check(FindIn(changed).reason == ArchiveReason::kBroken, "next header", "a start header that fails its CRC is broken");
  Check(FindIn(SignatureHeader(0, prvsly::admin::kHeaderBytesMax + 1, 0)).reason == ArchiveReason::kUnsupported, "next header", "a next header larger than the reader takes is unsupported");
  Check(FindIn(Sealed({}, {kFilesInfo, 0, kEnd})).reason == ArchiveReason::kUnsupported, "next header", "a next header that is neither plain nor encoded is unsupported");
  Check(FindIn(Sealed({}, {kHighBit})).reason == ArchiveReason::kBroken, "next header", "a next header that ends inside its first number is broken");
  const auto &system = kKnownSystems.back();
  TailArchive moved{ReadTestFile(std::string{system.identifier} + std::string{kTailSuffix}), system.archive_bytes + kTailArchiveBytes};
  Check(FindDisk(moved, kSmallestDiskBytes).reason == ArchiveReason::kUnreadable, "next header", "a next header the source cannot read is unreadable");
}

/**
 * @brief Why an archive whose next header is an encoded header of a layout's streams holds a disk or not.
 * @param layout The packed streams and the blocks the header lies in; the other parts are not used.
 * @return The reason `FindDisk()` gives.
 */
ArchiveReason ReasonOfEncoded(const Layout &layout) { return FindIn(Sealed(Bytes(kPackedBytes), Join({{kEncodedHeader}, layout.pack_info, layout.unpack_info, {kEnd}}))).reason; }

/**
 * @brief An encoded header is refused where its block is not one of plain LZMA, it lies outside the archive, or it does not unpack.
 */
void TestEncodedHeaderRefusals() {
  Layout copied;
  copied.unpack_info = UnpackInfo(1, CopyFolder(), Number(kBlockBytes), {});
  Check(ReasonOfEncoded(copied) == ArchiveReason::kUnsupported, "encoded header", "a header packed other than with LZMA is unsupported");
  Layout far;
  far.pack_info = Join({{kPackInfo}, Number(kBeyondAnyArchive), {1, kSize}, Number(kPackedBytes), {kEnd}});
  Check(ReasonOfEncoded(far) == ArchiveReason::kBroken, "encoded header", "a packed header past the archive's end is broken");
  Layout empty;
  empty.unpack_info = UnpackInfo(1, LzmaFolder(), Number(0), {});
  Check(ReasonOfEncoded(empty) == ArchiveReason::kUnsupported, "encoded header", "a header that unpacks to nothing is unsupported");
  Layout large;
  large.unpack_info = UnpackInfo(1, LzmaFolder(), Number(prvsly::admin::kHeaderBytesMax + 1), {});
  Check(ReasonOfEncoded(large) == ArchiveReason::kUnsupported, "encoded header", "a header that unpacks to more than the reader takes is unsupported");
  Layout stray;
  stray.unpack_info = {kName};
  Check(ReasonOfEncoded(stray) == ArchiveReason::kBroken, "encoded header", "a property the encoded header does not have is broken");
  const Layout plain;
  const Bytes next = Join({{kEncodedHeader}, plain.pack_info, plain.unpack_info, {kEnd}});
  TailArchive gap{Join({SignatureHeader(kTailArchiveBytes - kSignatureBytes - next.size(), next.size(), prvsly::admin::SevenZipCrc(0, next)), next}), kTailArchiveBytes};
  Check(FindDisk(gap, kLeastDiskBytes).reason == ArchiveReason::kUnreadable, "encoded header", "a packed header the source cannot read is unreadable");
  WholeArchive changed{ReadTestFile(kSmallSystem)};
  changed.Content().at(kSmallPackedHeaderAt + kChangedHeaderByte) ^= 1U;
  Check(FindDisk(changed, kLeastDiskBytes).reason == ArchiveReason::kBroken, "encoded header", "a packed header that does not unpack to its CRC is broken");
}

/// The CRCs of Previous's ROMs as every system's archive names them, by `kArchiveRomNames`.
constexpr std::array<std::uint32_t, kArchiveRoms> kRomCrcs{0x54DF32B9, 0xF47E0BFE, 0xFBC3A2CD};

/// Where the three ROMs end in the block they lie in: `327680` bytes, 64 KiB and twice 128 KiB.
constexpr std::uint64_t kRomsEnd = std::uint64_t{320} * 1024;

/// The packed bytes of the mirror's block 0, which holds the three ROMs alone: `74188`.
constexpr std::uint64_t kMirrorRomsPacked = 74188;

/**
 * @brief Checks that the three ROMs are found, each once with its CRC.
 * @param found What `FindRoms()` found.
 * @param name What the checks report under.
 */
void CheckRoms(const ArchiveRoms &found, const char *name) {
  Check(found.reason == ArchiveReason::kFound && found.count == kArchiveRoms, name, "the three ROMs are found");
  bool named = true;
  for (std::size_t index = 0; index < found.count; ++index) {
    const auto &rom = found.roms.at(index);
    const auto place = static_cast<std::size_t>(std::find(kArchiveRomNames.begin(), kArchiveRomNames.end(), rom.name) - kArchiveRomNames.begin());
    named = named && place < kArchiveRoms && rom.crc == kRomCrcs.at(place);
  }
  Check(named, name, "each ROM is found by its name with p7zip's CRC");
  Check(found.props.front() == kLzmaBitsByte, name, "their block's LZMA properties are read");
}

/**
 * @brief Each system's archive names the three ROMs: the published ones in the disk's block ahead of the disk, the mirror's in block 0 alone.
 */
void TestRomsInSystems() {
  for (std::size_t index = 0; index < kKnownSystems.size(); ++index) {
    const auto &system = kKnownSystems.at(index);
    const std::string name = std::string{system.identifier} + " ROMs";
    TailArchive published{ReadTestFile(std::string{system.identifier} + std::string{kTailSuffix}), system.archive_bytes};
    const ArchiveRoms roms = FindRoms(published);
    CheckRoms(roms, name.c_str());
    Check(roms.pack_offset == kFirstPackOffset && roms.pack_bytes == kExpected.at(index).packed && roms.unpack_bytes <= kExpected.at(index).skip,
          name.c_str(), "the published ROMs lie in the disk's block, ahead of the disk");
    const std::string mirror_name = name + " mirror";
    TailArchive mirror{ReadTestFile(std::string{system.identifier} + std::string{kMirrorTailSuffix}), system.mirror_bytes};
    const ArchiveRoms mirrored = FindRoms(mirror);
    CheckRoms(mirrored, mirror_name.c_str());
    Check(mirrored.pack_offset == kFirstPackOffset && mirrored.pack_bytes == kMirrorRomsPacked && mirrored.unpack_bytes == kRomsEnd,
          mirror_name.c_str(), "the mirror's ROMs fill block 0");
  }
}

/// The small archive whose stand-ins of the ROMs lie in a folder of their own, ahead of a text file and a disk.
constexpr const char *kSmallRoms = "small-roms.7z";

/// The CRCs of its stand-ins, by `kArchiveRomNames`, as p7zip lists them.
constexpr std::array<std::uint32_t, kArchiveRoms> kSmallRomCrcs{0xDF6FD768, 0xBB9C5040, 0xAD3F2C6C};

/**
 * @brief The stand-ins of the ROMs in a folder of the small archive are found by their names and unpacked whole.
 */
void TestSmallRoms() {
  WholeArchive archive{ReadTestFile(kSmallRoms)};
  const ArchiveRoms roms = FindRoms(archive);
  Check(roms.reason == ArchiveReason::kFound && roms.count == kArchiveRoms && roms.unpack_bytes == kRomsEnd, "small ROMs",
        "the ROMs are found in their folder by their names alone");
  Check(roms.roms.at(0).crc == kSmallRomCrcs.at(0) && roms.roms.at(1).crc == kSmallRomCrcs.at(1) && roms.roms.at(2).crc == kSmallRomCrcs.at(2),
        "small ROMs", "each with p7zip's CRC");
  prvsly::HeapArray<std::uint8_t> block;
  Check(UnpackRoms(archive, roms, block) == ArchiveReason::kFound && block.Span().size() == kRomsEnd, "small ROMs",
        "their block is unpacked to the last ROM's end, each ROM with its CRC");
  const auto &second = roms.roms.at(1);
  Check(block.Span()[static_cast<std::size_t>(second.skip_bytes)] == 29 && second.bytes == std::uint64_t{128} * 1024, "small ROMs",
        "a ROM is its bytes from where it starts in the block");
  ArchiveRoms wrong = roms;
  wrong.roms.at(2).crc ^= 1U;
  Check(UnpackRoms(archive, wrong, block) == ArchiveReason::kBroken, "small ROMs", "a ROM that is not its CRC is broken");
  WholeArchive none{ReadTestFile(kSmallSystem)};
  const ArchiveRoms nothing = FindRoms(none);
  Check(nothing.reason == ArchiveReason::kFound && nothing.count == 0 && UnpackRoms(none, nothing, block) == ArchiveReason::kUnsupported,
        "small ROMs", "an archive without ROMs has none, and none are unpacked");
}

}  // namespace

int main() {
  TestSystems();
  TestMirrorSystems();
  TestTooSmall();
  TestTwoDisks();
  TestBrokenNextHeader();
  TestNotSevenZip();
  TestTruncated();
  TestSmallArchive();
  TestBuiltArchive();
  TestDiskInSecondBlock();
  TestPackInfoRefusals();
  TestFolderRefusals();
  TestUnpackInfoRefusals();
  TestSubStreamRefusals();
  TestFileRefusals();
  TestNextHeaderRefusals();
  TestEncodedHeaderRefusals();
  TestRomsInSystems();
  TestSmallRoms();
  return prvsly::test::Finish();
}
