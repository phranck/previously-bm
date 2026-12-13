/**
 * @file memory_archive.hpp
 * @brief A whole 7z archive held in memory, as an `ArchiveSource`.
 *
 * The Pi reads the archive it fetched from the card a piece at a time. The
 * program that makes a release's card images (`boards/desktop/card-system`)
 * and the host tests hold an archive of tens of megabytes at most, and read it
 * from memory. Pure, so the host tests of `interface/admin-setup` use it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_SETUP_MEMORY_ARCHIVE_HPP_
#define PRVSLY_INTERFACE_ADMIN_SETUP_MEMORY_ARCHIVE_HPP_

#include "interface/admin-setup/seven_zip.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace prvsly::admin {

/** @brief A whole archive in memory. */
class MemoryArchive final : public ArchiveSource {
public:
  /**
   * @brief Holds an archive.
   * @param bytes The archive's bytes.
   */
  explicit MemoryArchive(std::vector<std::uint8_t> bytes) : m_Bytes(std::move(bytes)) {}

  [[nodiscard]] std::uint64_t Bytes() const override { return m_Bytes.size(); }

  [[nodiscard]] bool ReadAt(std::uint64_t offset, std::span<std::uint8_t> into) override {
    if (offset > m_Bytes.size() || into.size() > m_Bytes.size() - offset) {
      return false;
    }
    std::ranges::copy(std::span{m_Bytes}.subspan(static_cast<std::size_t>(offset), into.size()), into.begin());
    return true;
  }

  /**
   * @brief The archive's bytes, which the holder may read or change.
   * @return They.
   */
  std::vector<std::uint8_t> &Content() { return m_Bytes; }

private:
  std::vector<std::uint8_t> m_Bytes;  ///< The archive; set by the constructor.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_SETUP_MEMORY_ARCHIVE_HPP_
