/**
 * @file archive_files_test.hpp
 * @brief The archives the host tests of `interface/admin-setup` read, as `ArchiveSource`s.
 *
 * `testdata/` holds two kinds (its `README.md` says how each was made). A
 * `.7z-tail` file holds a system's archive in part: its signature header
 * and everything from the packed header to the end, about four hundred
 * bytes of an archive of tens of megabytes. `TailArchive` answers reads of
 * those parts and refuses the rest, so a test also shows that finding the
 * disk reads nothing of the packed files. A `.7z` file is a whole small
 * archive, which `WholeArchive` reads as it is.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_SETUP_ARCHIVE_FILES_TEST_HPP_
#define PRVSLY_INTERFACE_ADMIN_SETUP_ARCHIVE_FILES_TEST_HPP_

#include "interface/admin-setup/seven_zip.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace prvsly::admin::test {

/// The folder of the test files, from the tree's root, where the host tests run.
inline constexpr const char *kTestData = "interface/admin-setup/testdata/";

/// The bytes of a 7z archive's signature header, which a `.7z-tail` file begins with: `32`.
inline constexpr std::size_t kSignatureBytes = 32;

/// The small archive p7zip made: `first.txt`, `last.txt` and the disk `system.dd`, in that order in one block.
inline constexpr const char *kSmallSystem = "small-system.7z";

/// The bytes ahead of the small archive's disk in its block, its two text files: `1100`.
inline constexpr std::uint64_t kSmallSkipBytes = 1100;

/// The bytes of the small archive's disk: `98304`, 96 KiB.
inline constexpr std::uint64_t kSmallDiskBytes = 98304;

/// The CRC-32 p7zip names for the small archive's disk.
inline constexpr std::uint32_t kSmallDiskCrc = 0xCC96C675;

/**
 * @brief The small archive's disk's byte at an offset: a pattern that LZMA packs well and that shifts every 4096 bytes, so a byte out of place shows.
 * @param offset Where in the disk, from `0` to `kSmallDiskBytes`.
 * @return The byte, `((offset % 1000) * 13 + offset / 4096) & 0xFF`, as the script that made the archive wrote it.
 */
inline std::uint8_t SmallDiskByte(std::uint64_t offset) {
  constexpr std::uint64_t kCycle = 1000;
  constexpr std::uint64_t kStep = 13;
  constexpr std::uint64_t kPage = 4096;
  constexpr std::uint64_t kByteMask = 0xFF;
  return static_cast<std::uint8_t>(((offset % kCycle) * kStep + offset / kPage) & kByteMask);
}

/**
 * @brief Reads a test file whole.
 * @param name Its name in `kTestData`.
 * @return Its bytes; none if it cannot be read.
 */
inline std::vector<std::uint8_t> ReadTestFile(const std::string &name) {
  std::ifstream file{std::string{kTestData} + name, std::ios::binary};
  return {std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
}

/** @brief A whole archive in memory. */
class WholeArchive final : public ArchiveSource {
public:
  /**
   * @brief Holds an archive.
   * @param bytes The archive's bytes.
   */
  explicit WholeArchive(std::vector<std::uint8_t> bytes) : m_Bytes(std::move(bytes)) {}

  [[nodiscard]] std::uint64_t Bytes() const override { return m_Bytes.size(); }

  [[nodiscard]] bool ReadAt(std::uint64_t offset, std::span<std::uint8_t> into) override {
    if (offset > m_Bytes.size() || into.size() > m_Bytes.size() - offset) {
      return false;
    }
    std::ranges::copy(std::span{m_Bytes}.subspan(static_cast<std::size_t>(offset), into.size()), into.begin());
    return true;
  }

  /**
   * @brief The archive's bytes, which a test may change.
   * @return They.
   */
  std::vector<std::uint8_t> &Content() { return m_Bytes; }

private:
  std::vector<std::uint8_t> m_Bytes; ///< The archive.
};

/** @brief An archive of which only the signature header and the tail are kept. */
class TailArchive final : public ArchiveSource {
public:
  /**
   * @brief Holds the parts of an archive.
   * @param kept The signature header, then the tail.
   * @param archive_bytes The whole archive's size.
   */
  TailArchive(std::vector<std::uint8_t> kept, std::uint64_t archive_bytes) : m_Kept(std::move(kept)), m_nBytes(archive_bytes) {}

  [[nodiscard]] std::uint64_t Bytes() const override { return m_nBytes; }

  [[nodiscard]] bool ReadAt(std::uint64_t offset, std::span<std::uint8_t> into) override {
    const std::uint64_t tail_start = m_nBytes - (m_Kept.size() - kSignatureBytes);
    std::uint64_t from = 0;
    if (offset + into.size() <= kSignatureBytes) {
      from = offset;
    } else if (offset >= tail_start && offset + into.size() <= m_nBytes) {
      from = kSignatureBytes + (offset - tail_start);
    } else {
      return false;
    }
    std::ranges::copy(std::span{m_Kept}.subspan(static_cast<std::size_t>(from), into.size()), into.begin());
    return true;
  }

  /**
   * @brief The kept bytes, which a test may change.
   * @return They: the signature header, then the tail.
   */
  std::vector<std::uint8_t> &Kept() { return m_Kept; }

private:
  std::vector<std::uint8_t> m_Kept; ///< The signature header and the tail.
  std::uint64_t m_nBytes = 0;       ///< The whole archive's size; `0` at the start.
};

}  // namespace prvsly::admin::test

#endif  // PRVSLY_INTERFACE_ADMIN_SETUP_ARCHIVE_FILES_TEST_HPP_
