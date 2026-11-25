/**
 * @file seven_zip_test.cpp
 * @brief Host tests of finding a system's disk in its 7z archive (`seven_zip.hpp`).
 *
 * The six systems' archives are read through the parts of them that
 * `testdata/` keeps, so each test also shows that the disk is found from the
 * headers alone. The expected places are what p7zip's `7z l -slt` lists for
 * the real archives; `testdata/README.md` says how they were taken.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-setup/seven_zip.hpp"

#include "core/testing/check.hpp"
#include "interface/admin-disks/known_systems.hpp"
#include "interface/admin-setup/archive_files_test.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::admin::ArchiveDisk;
using prvsly::admin::ArchiveReason;
using prvsly::admin::FindDisk;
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

/**
 * @brief Each system's disk is found where p7zip lists it.
 */
void TestSystems() {
  for (std::size_t index = 0; index < kKnownSystems.size(); ++index) {
    const auto &system = kKnownSystems.at(index);
    const ExpectedDisk &expected = kExpected.at(index);
    const std::string name{system.identifier};
    TailArchive archive{ReadTestFile(name + std::string{kTailSuffix}), system.archive_bytes};
    const ArchiveDisk found = FindDisk(archive, kSmallestDiskBytes);
    const auto &disk = found.disk;
    Check(system.identifier == expected.identifier, name.c_str(), "the table lists the systems in their order");
    Check(found.reason == ArchiveReason::kFound, name.c_str(), "the disk is found");
    Check(disk.disk_bytes == kUnpackedBytes, name.c_str(), "the disk has the unpacked size");
    Check(disk.disk_crc == expected.crc, name.c_str(), "the disk's CRC is p7zip's");
    Check(disk.skip_bytes == expected.skip, name.c_str(), "the files ahead of the disk are skipped");
    Check(disk.pack_offset == kFirstPackOffset, name.c_str(), "the packed stream starts after the signature header");
    Check(disk.pack_bytes == expected.packed, name.c_str(), "the packed stream has p7zip's size");
    Check(disk.props.front() == kLzmaBitsByte && disk.props.at(kDictionaryByteAt) == expected.dictionary, name.c_str(),
          "the block's LZMA properties are read");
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

}  // namespace

int main() {
  TestSystems();
  TestTooSmall();
  TestTwoDisks();
  TestBrokenNextHeader();
  TestNotSevenZip();
  TestTruncated();
  TestSmallArchive();
  return prvsly::test::Finish();
}
