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
#include <span>
#include <string_view>

namespace prvsly::next {

namespace {

/// The most bytes of a zone file compared: `64`, more than the longest
/// NeXTSTEP has for a fixed zone (`59`, `kNextZoneFileBytesMax`).
constexpr std::size_t kZoneBytesMax = 64;

/**
 * @brief Whether the image's file at a path holds a zone file byte for byte.
 * @param image The image.
 * @param path The file's path.
 * @param zone The zone file's bytes, at most `kZoneBytesMax`.
 * @return `true` if the file is there, as long as the zone, and the same.
 */
bool HoldsZone(ImageStorage &image, std::string_view path, std::span<const std::byte> zone) {
  const auto file = FindNextFile(image, path);
  std::array<std::byte, kZoneBytesMax> bytes{};
  if (!file.has_value() || file->size != zone.size() || zone.size() > bytes.size()) {
    return false;
  }
  const std::span<std::byte> read = std::span{bytes}.first(zone.size());
  return image.Read(file->offset, read) && std::ranges::equal(read, zone);
}

}  // namespace

NextZoneChange SetNextZone(ImageStorage &image, bool applied, std::string_view zone_name, std::span<const std::byte> zone) {
  if (!applied) {
    return NextZoneChange::kLeftToNextstep;
  }
  TextLine path;
  path << kNextZoneFolder << zone_name;
  if (zone_name.empty() || !HoldsZone(image, path.View(), zone)) {
    return NextZoneChange::kNoZoneFile;
  }
  return PointNextName(image, kNextZonePath, path.View()) ? NextZoneChange::kSet : NextZoneChange::kNotSet;
}

}  // namespace prvsly::next
