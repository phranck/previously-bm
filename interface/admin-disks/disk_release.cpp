/**
 * @file disk_release.cpp
 * @brief Reads the release file of a disk image on the card (`disk_release.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-disks/disk_release.hpp"

#include "core/text/text_bytes.hpp"

#include <algorithm>
#include <array>
#include <optional>

namespace prvsly::admin {

bool CardImage::Read(std::uint64_t offset, std::span<std::byte> out) { return m_pStore->ReadAt(m_Path, offset, CharsOfBytes(out)); }

bool CardImage::Write(std::uint64_t /*offset*/, std::span<const std::byte> /*data*/) { return false; }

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
