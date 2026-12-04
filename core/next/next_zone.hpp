/**
 * @file next_zone.hpp
 * @brief Writes a time zone into NeXTSTEP's `localtime` on a disk image, while
 *        the switch that applies the Pi's zone to NeXTSTEP is on.
 *
 * NeXTSTEP reads its zone from `/private/etc/zoneinfo/localtime`. On a fresh
 * NeXTSTEP it is a hard link to `US/Pacific`. Once a zone is chosen in
 * NeXTSTEP's Preferences, whose `/usr/lib/Preferences/set_time_zone` links it
 * anew, it is a symbolic link to `/etc/zoneinfo/<zone>`, which
 * `FindNextFile()` follows. Either way a write goes over the contents of the
 * chosen zone's file, so that file holds the zone as well. Pure computation over an `ImageStorage`
 * (`next_ufs.hpp`), so `core/next/next_zone_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NEXT_NEXT_ZONE_HPP_
#define PRVSLY_CORE_NEXT_NEXT_ZONE_HPP_

#include "core/next/next_ufs.hpp"

#include <cstddef>
#include <span>

namespace prvsly::next {

/// Where NeXTSTEP keeps its time zone in its root file system:
/// `"/private/etc/zoneinfo/localtime"`.
inline constexpr const char *kNextZonePath = "/private/etc/zoneinfo/localtime";

/** @brief What `WriteNextZone()` did with a disk image. */
enum class NextZoneWrite {
  /// The zone is in `localtime` now.
  kWritten,
  /// The switch is off: NeXTSTEP keeps its own zone, and nothing is read or
  /// written.
  kLeftToNextstep,
  /// The image has no `localtime` that `FindNextFile()` finds, `localtime` is
  /// shorter than the zone, or the write failed.
  kNotWritten,
};

/**
 * @brief Writes a zone file over the contents of the image's `localtime`
 *        while the switch is on.
 *
 * The file's bytes after the zone are left as they were, since the zone file
 * says how long it is, and so is its size: no inode, block map or directory
 * changes.
 *
 * @param image The disk image.
 * @param applied The switch that applies the Pi's zone to NeXTSTEP
 *        (`PRVSLY_SETTING_TIMEZONE_NEXTSTEP`): `true` writes, `false` leaves
 *        the image alone.
 * @param zone The zone file's bytes (`NextZoneFile()` in
 *        `core/network/time_zone.hpp`).
 * @return `NextZoneWrite::kWritten` once the zone is in `localtime`;
 *         `NextZoneWrite::kLeftToNextstep` with the switch off;
 *         `NextZoneWrite::kNotWritten` otherwise.
 */
[[nodiscard]] NextZoneWrite WriteNextZone(ImageStorage &image, bool applied, std::span<const std::byte> zone);

}  // namespace prvsly::next

#endif  // PRVSLY_CORE_NEXT_NEXT_ZONE_HPP_
