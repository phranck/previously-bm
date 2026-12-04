/**
 * @file next_zone.hpp
 * @brief Points NeXTSTEP's `localtime` on a disk image at NeXTSTEP's own file
 *        of a time zone, while the switch that applies the Pi's zone to
 *        NeXTSTEP is on.
 *
 * NeXTSTEP reads its zone from `/private/etc/zoneinfo/localtime`. On a fresh
 * NeXTSTEP it is a hard link to `US/Pacific`. Once a zone is chosen in
 * NeXTSTEP's Preferences, whose `/usr/lib/Preferences/set_time_zone` links it
 * anew, it is a symbolic link to `/etc/zoneinfo/<zone>`. NeXTSTEP has a file
 * of its own for UTC and every whole hour from UTC-12 to UTC+13, such as
 * `GMT+1`. `SetNextZone()` points `localtime` at that file, as Preferences
 * would, and writes no zone file's contents, so every zone NeXTSTEP offers
 * stays as NeXTSTEP has it. Pure computation over an `ImageStorage`
 * (`next_ufs.hpp`), so `core/next/next_zone_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NEXT_NEXT_ZONE_HPP_
#define PRVSLY_CORE_NEXT_NEXT_ZONE_HPP_

#include "core/next/next_ufs.hpp"

#include <cstddef>
#include <span>
#include <string_view>

namespace prvsly::next {

/// Where NeXTSTEP keeps its time zone in its root file system:
/// `"/private/etc/zoneinfo/localtime"`.
inline constexpr std::string_view kNextZonePath = "/private/etc/zoneinfo/localtime";

/// The folder of NeXTSTEP's zone files, as Preferences writes it into the
/// link `localtime`: `"/etc/zoneinfo/"`.
inline constexpr std::string_view kNextZoneFolder = "/etc/zoneinfo/";

/** @brief What `SetNextZone()` did with a disk image. */
enum class NextZoneChange {
  /// `localtime` leads to NeXTSTEP's own file of the zone now.
  kSet,
  /// The switch is off: NeXTSTEP keeps its own zone, and nothing is read or
  /// written.
  kLeftToNextstep,
  /// NeXTSTEP has no file of its own for the zone, or the image's file of
  /// that name holds another zone; nothing is written.
  kNoZoneFile,
  /// The image has no `localtime` that can be pointed elsewhere, or a write
  /// failed.
  kNotSet,
};

/**
 * @brief Points the image's `localtime` at NeXTSTEP's own file of a zone
 *        while the switch is on.
 *
 * The file must be in `kNextZoneFolder` and hold byte for byte the zone
 * file given, so `localtime` leads to the very zone the Pi is in.
 * `PointNextName()` does the pointing: no zone file's contents, no block and
 * no inode change hands.
 *
 * @param image The disk image.
 * @param applied The switch that applies the Pi's zone to NeXTSTEP
 *        (`PRVSLY_SETTING_TIMEZONE_NEXTSTEP`): `true` points, `false` leaves
 *        the image alone.
 * @param zone_name The name of NeXTSTEP's file of the zone, as `"GMT+1"`
 *        (`NextZoneName()` in `core/network/time_zone.hpp`); empty where the
 *        zone has none.
 * @param zone The zone file's bytes (`NextZoneFile()` in the same header).
 * @return `NextZoneChange::kSet` once `localtime` leads to the file;
 *         `NextZoneChange::kLeftToNextstep` with the switch off;
 *         `NextZoneChange::kNoZoneFile` where the file is not there or holds
 *         other bytes; `NextZoneChange::kNotSet` otherwise.
 */
[[nodiscard]] NextZoneChange SetNextZone(ImageStorage &image, bool applied, std::string_view zone_name, std::span<const std::byte> zone);

}  // namespace prvsly::next

#endif  // PRVSLY_CORE_NEXT_NEXT_ZONE_HPP_
