/**
 * @file next_zone.cpp
 * @brief Writes a time zone into NeXTSTEP's `localtime` while the switch is
 *        on: see `next_zone.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/next/next_zone.hpp"

#include "core/next/next_ufs.hpp"

#include <cstddef>
#include <span>

namespace prvsly::next {

NextZoneWrite WriteNextZone(ImageStorage &image, bool applied, std::span<const std::byte> zone) {
  if (!applied) {
    return NextZoneWrite::kLeftToNextstep;
  }
  const auto file = FindNextFile(image, kNextZonePath);
  return file.has_value() && file->size >= zone.size() && image.Write(file->offset, zone) ? NextZoneWrite::kWritten
                                                                                         : NextZoneWrite::kNotWritten;
}

}  // namespace prvsly::next
