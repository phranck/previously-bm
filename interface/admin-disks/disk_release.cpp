/**
 * @file disk_release.cpp
 * @brief Reads the release file of a disk image on the card (`disk_release.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-disks/disk_release.hpp"

#include "core/next/next_ufs.hpp"
#include "core/text/text_bytes.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace prvsly::admin {
namespace {

/** @brief A disk image on the card, read through the store and never written, as `next::FindNextFile()` reads one. */
class CardImage final : public next::ImageStorage {
public:
  /**
   * @brief The image at a path.
   * @param store The card; it outlives the image.
   * @param path The image's path; it outlives the image.
   */
  CardImage(DiskStore &store, std::string_view path) : m_pStore(&store), m_Path(path) {}

  /**
   * @brief Reads bytes of the image with a handle of its own (`DiskStore::ReadAt()`).
   * @param offset Where they start.
   * @param out Where they go.
   * @return `true` once @p out is filled.
   */
  [[nodiscard]] bool Read(std::uint64_t offset, std::span<std::byte> out) override {
    return m_pStore->ReadAt(m_Path, offset, CharsOfBytes(out));
  }

  /**
   * @brief Refuses every write, because the admin only looks into the image.
   * @return `false`.
   */
  [[nodiscard]] bool Write(std::uint64_t /*offset*/, std::span<const std::byte> /*data*/) override { return false; }

private:
  DiskStore *m_pStore;      ///< The card; never null.
  std::string_view m_Path;  ///< The image's path.
};

}  // namespace

const KnownSystem *SystemOnDisk(DiskStore &store, std::string_view image) {
  CardImage card_image(store, image);
  const std::optional<next::FileExtent> extent = next::FindNextFile(card_image, kVersionFilePath);
  if (!extent) {
    return nullptr;
  }
  std::array<char, kVersionReadBytes> bytes{};
  const std::size_t length = static_cast<std::size_t>(std::min<std::uint64_t>(extent->size, bytes.size()));
  if (!store.ReadAt(image, extent->offset, std::span<char>(bytes).first(length))) {
    return nullptr;
  }
  return FindSystemOfRelease(std::string_view(bytes.data(), length));
}

}  // namespace prvsly::admin
