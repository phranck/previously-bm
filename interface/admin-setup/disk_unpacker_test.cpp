/**
 * @file disk_unpacker_test.cpp
 * @brief Host tests of unpacking a disk piece by piece (`disk_unpacker.hpp`).
 *
 * The disk of `testdata/small-system.7z` is unpacked with the packed stream
 * handed over in pieces of several sizes, and compared byte by byte with the
 * pattern the archive was made from. The broken cases change the archive or
 * the place `FindDisk()` gave.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-setup/disk_unpacker.hpp"

#include "core/testing/check.hpp"
#include "interface/admin-setup/archive_files_test.hpp"
#include "interface/admin-setup/seven_zip.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace {

using prvsly::admin::ArchiveReason;
using prvsly::admin::DiskInArchive;
using prvsly::admin::DiskUnpacker;
using prvsly::admin::DiskWriter;
using prvsly::admin::FindDisk;
using prvsly::admin::kDictionaryBytesMax;
using prvsly::admin::kUnpackBytesPerStep;
using prvsly::admin::UnpackProgress;
using prvsly::admin::UnpackStep;
using prvsly::admin::test::kSmallDiskBytes;
using prvsly::admin::test::kSmallSystem;
using prvsly::admin::test::ReadTestFile;
using prvsly::admin::test::SmallDiskByte;
using prvsly::admin::test::WholeArchive;
using prvsly::test::Check;

/// The most calls one unpacking may take before a test gives up on it: `1000000`, far more than any piece size here needs.
constexpr std::size_t kCallsMax = 1'000'000;

/// The step the step bound's test unpacks in: `32768`, 32 KiB, a third of the small disk.
constexpr std::size_t kSmallStepBytes = std::size_t{32} * 1024;

/// The bits of a byte: `8`.
constexpr unsigned kBitsPerByte = 8;

/// Where the LZMA properties hold the dictionary's size, little-endian: from byte `1`.
constexpr std::size_t kDictionarySizeAt = 1;

/** @brief Keeps what it is given, or refuses it. */
class MemoryWriter final : public DiskWriter {
public:
  /**
   * @brief Starts empty.
   * @param refuse `true` to refuse every write; `false`, the default, to keep them.
   */
  explicit MemoryWriter(bool refuse = false) : m_bRefuse(refuse) {}

  [[nodiscard]] bool Write(std::span<const std::uint8_t> bytes) override {
    if (m_bRefuse) {
      return false;
    }
    m_Bytes.insert(m_Bytes.end(), bytes.begin(), bytes.end());
    m_nLargestWrite = std::max(m_nLargestWrite, bytes.size());
    ++m_nWrites;
    return true;
  }

  /**
   * @brief What was written.
   * @return The bytes, in order.
   */
  [[nodiscard]] const std::vector<std::uint8_t> &Bytes() const { return m_Bytes; }

  /**
   * @brief The most bytes one write was given.
   * @return From `0`, none written, upwards.
   */
  [[nodiscard]] std::size_t LargestWrite() const { return m_nLargestWrite; }

  /**
   * @brief How many writes were kept.
   * @return From `0` upwards.
   */
  [[nodiscard]] std::size_t Writes() const { return m_nWrites; }

private:
  std::vector<std::uint8_t> m_Bytes; ///< What was written; empty at the start.
  std::size_t m_nLargestWrite = 0;   ///< The most bytes one write was given; `0` at the start.
  std::size_t m_nWrites = 0;         ///< How many writes were kept; `0` at the start.
  bool m_bRefuse = false;            ///< Whether every write is refused; `false` by default.
};

/**
 * @brief Unpacks a disk, handing the packed stream over in pieces.
 * @param archive The archive's bytes.
 * @param disk Where the disk lies.
 * @param piece The packed bytes each call is given at most, from `1`.
 * @param writer Where the disk goes.
 * @param step The most bytes one call decodes (`DiskUnpacker::Begin()`); `kUnpackBytesPerStep` by default.
 * @return The step the unpacking ended on; `UnpackStep::kMore` if it did not end within `kCallsMax` calls, or `UnpackStep::kBroken` if `Begin()` refused.
 */
UnpackStep UnpackInPieces(const std::vector<std::uint8_t> &archive, const DiskInArchive &disk, std::size_t piece, DiskWriter &writer, std::size_t step = kUnpackBytesPerStep) {
  DiskUnpacker unpacker;
  if (!unpacker.Begin(disk, step)) {
    return UnpackStep::kBroken;
  }
  const std::span<const std::uint8_t> packed = std::span{archive}.subspan(static_cast<std::size_t>(disk.pack_offset));
  std::size_t at = 0;
  for (std::size_t call = 0; call < kCallsMax; ++call) {
    const std::span<const std::uint8_t> next = packed.subspan(at, std::min(piece, packed.size() - at));
    const UnpackProgress progress = unpacker.Unpack(next, writer);
    at += progress.taken;
    if (progress.step != UnpackStep::kMore) {
      return progress.step;
    }
  }
  return UnpackStep::kMore;
}

/**
 * @brief Whether bytes are the small archive's disk.
 * @param bytes What was unpacked.
 * @return `true` if they are its `kSmallDiskBytes` bytes, each as `SmallDiskByte()` has it.
 */
bool IsSmallDisk(const std::vector<std::uint8_t> &bytes) {
  if (bytes.size() != kSmallDiskBytes) {
    return false;
  }
  for (std::size_t offset = 0; offset < bytes.size(); ++offset) {
    if (bytes.at(offset) != SmallDiskByte(offset)) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Finds the small archive's disk.
 * @param archive The archive's bytes.
 * @return Where its disk lies; all `0` if it is not found, which the first check notes.
 */
DiskInArchive SmallDisk(const std::vector<std::uint8_t> &archive) {
  WholeArchive source{archive};
  const auto found = FindDisk(source, 1);
  Check(found.reason == ArchiveReason::kFound, "small disk", "the disk is found");
  return found.disk;
}

/**
 * @brief The disk comes out whole and checked, whatever pieces the packed stream comes in.
 */
void TestPieces() {
  const std::vector<std::uint8_t> archive = ReadTestFile(kSmallSystem);
  const DiskInArchive disk = SmallDisk(archive);
  constexpr std::array<std::size_t, 4> kPieces{1, 7, 4096, std::size_t{1} << 30U};
  for (const std::size_t piece : kPieces) {
    MemoryWriter writer;
    const std::string name = "pieces of " + std::to_string(piece);
    Check(UnpackInPieces(archive, disk, piece, writer, kSmallStepBytes) == UnpackStep::kDone, name.c_str(), "the unpacking is done");
    Check(IsSmallDisk(writer.Bytes()), name.c_str(), "the disk's bytes are the pattern");
  }
}

/**
 * @brief The whole packed stream at once still comes out at most the step `Begin()` was given a call, so a step of the fetch decodes no more than that.
 */
void TestStepBound() {
  const std::vector<std::uint8_t> archive = ReadTestFile(kSmallSystem);
  const DiskInArchive disk = SmallDisk(archive);
  MemoryWriter writer;
  Check(UnpackInPieces(archive, disk, static_cast<std::size_t>(disk.pack_bytes), writer, kSmallStepBytes) == UnpackStep::kDone, "step bound", "the unpacking is done");
  Check(kSmallStepBytes < kSmallDiskBytes, "step bound", "the disk takes more than one step");
  Check(writer.LargestWrite() <= kSmallStepBytes && writer.Writes() > 1, "step bound", "no call writes more than a step");
  MemoryWriter whole;
  Check(UnpackInPieces(archive, disk, static_cast<std::size_t>(disk.pack_bytes), whole) == UnpackStep::kDone && IsSmallDisk(whole.Bytes()), "step bound",
        "with the default step the disk comes out whole");
  DiskUnpacker unpacker;
  Check(!unpacker.Begin(disk, 0), "step bound", "a step of no bytes is refused");
}

/**
 * @brief A changed byte of the packed stream is noticed.
 */
void TestBrokenStream() {
  std::vector<std::uint8_t> archive = ReadTestFile(kSmallSystem);
  const DiskInArchive disk = SmallDisk(archive);
  archive.at(static_cast<std::size_t>(disk.pack_offset + disk.pack_bytes / 2)) ^= 1U;
  MemoryWriter writer;
  Check(UnpackInPieces(archive, disk, static_cast<std::size_t>(disk.pack_bytes), writer) == UnpackStep::kBroken, "broken stream", "a changed packed byte is broken");
}

/**
 * @brief A packed stream shorter than the disk needs is broken, not waited on.
 */
void TestShortStream() {
  const std::vector<std::uint8_t> archive = ReadTestFile(kSmallSystem);
  DiskInArchive disk = SmallDisk(archive);
  disk.pack_bytes /= 2;
  MemoryWriter writer;
  Check(UnpackInPieces(archive, disk, 1, writer) == UnpackStep::kBroken, "short stream", "a stream that ends early is broken");
}

/**
 * @brief A writer that refuses ends the unpacking.
 */
void TestRefusingWriter() {
  const std::vector<std::uint8_t> archive = ReadTestFile(kSmallSystem);
  const DiskInArchive disk = SmallDisk(archive);
  MemoryWriter writer{true};
  Check(UnpackInPieces(archive, disk, static_cast<std::size_t>(disk.pack_bytes), writer) == UnpackStep::kWriteFailed, "refusing writer", "a refused write ends it");
}

/**
 * @brief A dictionary larger than the most allowed is refused before any memory is taken.
 */
void TestLargeDictionary() {
  DiskInArchive disk = SmallDisk(ReadTestFile(kSmallSystem));
  const std::uint32_t too_large = kDictionaryBytesMax * 2;
  for (std::size_t index = 0; index < sizeof(too_large); ++index) {
    disk.props.at(kDictionarySizeAt + index) = static_cast<std::uint8_t>(too_large >> (kBitsPerByte * index));
  }
  DiskUnpacker unpacker;
  Check(!unpacker.Begin(disk), "large dictionary", "a dictionary over the most allowed is refused");
}

/**
 * @brief Unpacking before anything is begun, or after it ended, is broken.
 */
void TestNotBegun() {
  DiskUnpacker unpacker;
  MemoryWriter writer;
  Check(unpacker.Unpack({}, writer).step == UnpackStep::kBroken, "not begun", "nothing begun is broken");
  Check(unpacker.Begin(SmallDisk(ReadTestFile(kSmallSystem))), "not begun", "the disk is begun");
  unpacker.End();
  Check(unpacker.Unpack({}, writer).step == UnpackStep::kBroken, "not begun", "an ended unpacking is broken");
}

}  // namespace

int main() {
  TestPieces();
  TestStepBound();
  TestBrokenStream();
  TestShortStream();
  TestRefusingWriter();
  TestLargeDictionary();
  TestNotBegun();
  return prvsly::test::Finish();
}
