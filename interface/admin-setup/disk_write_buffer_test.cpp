/**
 * @file disk_write_buffer_test.cpp
 * @brief Host tests of handing a disk to the card in large writes (`disk_write_buffer.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-setup/disk_write_buffer.hpp"

#include "core/testing/check.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace {

using prvsly::admin::DiskWriteBuffer;
using prvsly::admin::DiskWriter;
using prvsly::admin::kCardClusterBytes;
using prvsly::admin::kDiskWriteBytes;
using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "disk write buffer";

/// The bytes of the disk the tests hand over: two buffers and a part, so the last write is short.
constexpr std::size_t kDiskBytes = kDiskWriteBytes * 2 + 12345;

/// The pieces the decoder hands the bytes over in: `1000003`, a size that fits neither the buffer nor a cluster.
constexpr std::size_t kPieceBytes = 1000003;

/// The prime the test pattern's bytes step by: `251`, so a byte out of place shows.
constexpr std::size_t kPatternPrime = 251;

/** @brief Keeps every write, or refuses them after a number of them. */
class MemoryWriter final : public DiskWriter {
public:
  [[nodiscard]] bool Write(std::span<const std::uint8_t> bytes) override {
    if (writes.size() == refuse_after) {
      return false;
    }
    writes.push_back(bytes.size());
    disk.insert(disk.end(), bytes.begin(), bytes.end());
    return true;
  }

  std::vector<std::size_t> writes{};                ///< Each write's size, in order; none at the start.
  std::vector<std::uint8_t> disk{};                 ///< What was written; empty at the start.
  std::size_t refuse_after = kDiskBytes;            ///< How many writes are kept before the rest are refused; more than any test makes by default.
};

/**
 * @brief The test disk's byte at an offset.
 * @param offset The offset.
 * @return The byte.
 */
std::uint8_t PatternByte(std::size_t offset) { return static_cast<std::uint8_t>(offset % kPatternPrime); }

/**
 * @brief The test disk.
 * @return Its `kDiskBytes` bytes.
 */
std::vector<std::uint8_t> Pattern() {
  std::vector<std::uint8_t> bytes(kDiskBytes);
  for (std::size_t offset = 0; offset < bytes.size(); ++offset) {
    bytes.at(offset) = PatternByte(offset);
  }
  return bytes;
}

/** @brief Checks that pieces of any size reach the card whole, in full buffers that end on clusters, with only the last write short. */
void TestLargeAlignedWrites() {
  const std::vector<std::uint8_t> disk = Pattern();
  DiskWriteBuffer buffer;
  MemoryWriter writer;
  Check(buffer.Begin(), kName, "the buffer takes its memory");
  bool added = true;
  for (std::size_t at = 0; at < disk.size(); at += kPieceBytes) {
    added = added && buffer.Add(std::span{disk}.subspan(at, std::min(kPieceBytes, disk.size() - at)), writer);
  }
  Check(added && writer.writes == std::vector<std::size_t>{kDiskWriteBytes, kDiskWriteBytes}, kName, "every full buffer goes to the card as one write");
  Check(buffer.Held() == kDiskBytes - kDiskWriteBytes * 2, kName, "the rest waits");
  Check(buffer.Flush(writer) && writer.writes.back() == kDiskBytes - kDiskWriteBytes * 2 && buffer.Held() == 0, kName, "a flush writes the rest");
  Check(writer.disk == disk, kName, "the card holds the disk byte for byte");
  Check(kDiskWriteBytes % kCardClusterBytes == 0 && kDiskWriteBytes >= std::size_t{1024} * 1024, kName, "a full write ends on a cluster and is at least 1 MiB");
  Check(buffer.Flush(writer) && writer.writes.size() == 3, kName, "a flush with nothing held writes nothing");
  buffer.End();
}

/** @brief Checks that a refused write is reported, and that a buffer not begun takes nothing. */
void TestRefusals() {
  const std::vector<std::uint8_t> disk = Pattern();
  DiskWriteBuffer buffer;
  MemoryWriter writer;
  Check(!buffer.Add(std::span{disk}.first(1), writer) && buffer.Add({}, writer), kName, "a buffer not begun refuses bytes, and takes none");
  Check(buffer.Begin(), kName, "the buffer takes its memory");
  writer.refuse_after = 0;
  Check(!buffer.Add(disk, writer), kName, "a refused full buffer is reported");
  Check(buffer.Add(std::span{disk}.first(1), writer) && !buffer.Flush(writer), kName, "a refused flush is reported");
}

}  // namespace

int main() {
  TestLargeAlignedWrites();
  TestRefusals();
  return prvsly::test::Finish();
}
