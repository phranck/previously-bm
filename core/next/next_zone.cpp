/**
 * @file next_zone.cpp
 * @brief Points NeXTSTEP's `localtime` at NeXTSTEP's own file of a time zone
 *        while the switch is on: see `next_zone.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/next/next_zone.hpp"

#include "core/next/next_ufs.hpp"
#include "core/text/text_line.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include <zlib.h>

namespace prvsly::next {

namespace {

/// The bytes read at a time to check a zone file: `512`, a sector.
constexpr std::size_t kCheckPieceBytes = 512;

/**
 * @brief The CRC-32 after more bytes.
 * @param crc The CRC-32 of what came before; zlib's start for none.
 * @param bytes The bytes: a piece of a zone file, or a whole one.
 * @return The CRC-32 of both.
 */
std::uint32_t CrcAfter(std::uint32_t crc, std::span<const std::byte> bytes) {
  return static_cast<std::uint32_t>(crc32(crc, reinterpret_cast<const Bytef *>(bytes.data()), static_cast<uInt>(bytes.size())));  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): zlib takes bytes as Bytef
}

/**
 * @brief Whether the image's file at a path is the zone file NeXTSTEP ships.
 * @param image The image.
 * @param path The file's path.
 * @param file Its length and CRC-32.
 * @return `true` if the file is there, as long, and of the same CRC-32.
 */
bool HoldsZone(ImageStorage &image, std::string_view path, const ZoneFileFacts &file) {
  const auto found = FindNextFile(image, path);
  if (!found.has_value() || found->size != file.bytes) {
    return false;
  }
  std::array<std::byte, kCheckPieceBytes> piece{};
  auto crc = static_cast<std::uint32_t>(crc32(0, Z_NULL, 0));
  for (std::uint64_t done = 0; done < found->size; done += piece.size()) {
    const std::span<std::byte> read = std::span{piece}.first(static_cast<std::size_t>(std::min<std::uint64_t>(piece.size(), found->size - done)));
    if (!image.Read(found->offset + done, read)) {
      return false;
    }
    crc = CrcAfter(crc, read);
  }
  return crc == file.crc;
}

}  // namespace

ZoneFileFacts FactsOf(std::string_view name, std::span<const std::byte> zone) {
  return {.name = name, .bytes = zone.size(), .crc = CrcAfter(static_cast<std::uint32_t>(crc32(0, Z_NULL, 0)), zone)};
}

NextZoneChange SetNextZone(ImageStorage &image, bool applied, const ZoneFileFacts &file) {
  if (!applied) {
    return NextZoneChange::kLeftToNextstep;
  }
  TextLine path;
  path << kNextZoneFolder << file.name;
  if (file.name.empty() || !HoldsZone(image, path.View(), file)) {
    return NextZoneChange::kNoZoneFile;
  }
  return PointNextName(image, kNextZonePath, path.View()) ? NextZoneChange::kSet : NextZoneChange::kNotSet;
}

}  // namespace prvsly::next
