/**
 * @file next_zone.cpp
 * @brief Writes a time zone into NeXTSTEP's `localtime` while it is still the
 *        image's own: see `next_zone.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/next/next_zone.hpp"

#include "core/next/next_ufs.hpp"

#include <cstddef>
#include <span>

namespace prvsly::next {

NextZoneWrite WriteNextZone(ImageStorage &image, std::span<const std::byte> zone) {
  const auto file = FindNextFile(image, kNextZonePath);
  const auto own = FindNextFile(image, kNextImageZonePath);
  if (!file.has_value() || !own.has_value()) {
    return NextZoneWrite::kNotWritten;
  }
  // Two names of one file share its first fragment; set_time_zone's link to
  // another zone gives `localtime` that zone's fragment.
  if (file->offset != own->offset) {
    return NextZoneWrite::kChosenInNextstep;
  }
  return file->size >= zone.size() && image.Write(file->offset, zone) ? NextZoneWrite::kWritten : NextZoneWrite::kNotWritten;
}

}  // namespace prvsly::next
