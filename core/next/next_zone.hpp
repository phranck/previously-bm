/**
 * @file next_zone.hpp
 * @brief Points NeXTSTEP's `localtime` on a disk image at NeXTSTEP's own file
 *        of a time zone, while the switch that applies the Pi's zone to
 *        NeXTSTEP is on.
 *
 * NeXTSTEP reads its zone from `/private/etc/zoneinfo/localtime`. On a fresh
 * NeXTSTEP it is a hard link to `US/Pacific`. Once a zone is chosen in
 * NeXTSTEP's Preferences, whose `/usr/lib/Preferences/set_time_zone` links it
 * anew, it is a symbolic link to `/etc/zoneinfo/<zone>`. NeXTSTEP has files
 * of its own for zones with daylight saving, such as `CET` or `US/Pacific`,
 * and for UTC and every whole hour from UTC-12 to UTC+13, such as `GMT+1`.
 * `SetNextZone()` points `localtime` at one of them, as Preferences would,
 * and writes no zone file's contents, so every zone NeXTSTEP offers stays as
 * NeXTSTEP has it. Pure computation over an `ImageStorage`
 * (`next_ufs.hpp`), so `core/next/next_zone_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NEXT_NEXT_ZONE_HPP_
#define PRVSLY_CORE_NEXT_NEXT_ZONE_HPP_

#include "core/next/next_ufs.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly::next {

/// Where NeXTSTEP keeps its time zone in its root file system:
/// `"/private/etc/zoneinfo/localtime"`.
inline constexpr std::string_view kNextZonePath = "/private/etc/zoneinfo/localtime";

/// The folder of NeXTSTEP's zone files, as Preferences writes it into the
/// link `localtime`: `"/etc/zoneinfo/"`.
inline constexpr std::string_view kNextZoneFolder = "/etc/zoneinfo/";

/** @brief Which of NeXTSTEP's zone files `localtime` is to lead to, and
 *         what it holds as NeXTSTEP ships it. */
struct ZoneFileFacts {
  /// Its name under `kNextZoneFolder`, as `"CET"` or `"GMT+1"`; empty by
  /// default, for none.
  std::string_view name{};
  /// Its length in bytes; `0` by default.
  std::uint64_t bytes = 0;
  /// Its CRC-32, as zlib's `crc32()` gives it; `0` by default.
  std::uint32_t crc = 0;
};

/**
 * @brief The facts of a zone file whose bytes are known, as
 *        `NextZoneFile()` in `core/network/time_zone.hpp` makes NeXTSTEP's
 *        fixed ones.
 * @param name Its name under `kNextZoneFolder`; empty for none.
 * @param zone Its bytes.
 * @return Its name, length and CRC-32.
 */
[[nodiscard]] ZoneFileFacts FactsOf(std::string_view name, std::span<const std::byte> zone);

/** @brief What `SetNextZone()` did with a disk image. */
enum class NextZoneChange {
  /// `localtime` leads to NeXTSTEP's own file of the zone now.
  kSet,
  /// The switch is off: NeXTSTEP keeps its own zone, and nothing is read or
  /// written.
  kLeftToNextstep,
  /// NeXTSTEP has no file of its own for the zone, or the image's file of
  /// that name is not the one NeXTSTEP ships, as one a program wrote over;
  /// nothing is written.
  kNoZoneFile,
  /// The image has no `localtime` that can be pointed elsewhere, or a write
  /// failed.
  kNotSet,
};

/**
 * @brief Points the image's `localtime` at NeXTSTEP's own file of a zone
 *        while the switch is on.
 *
 * The file must be in `kNextZoneFolder` and be the one NeXTSTEP ships, as
 * long and with the same CRC-32, so `localtime` leads to the very zone the
 * Pi is in. `PointNextName()` does the pointing: no zone file's contents, no
 * block and no inode change hands.
 *
 * @param image The disk image.
 * @param applied The switch that applies the Pi's zone to NeXTSTEP
 *        (`PRVSLY_SETTING_TIMEZONE_NEXTSTEP`): `true` points, `false` leaves
 *        the image alone.
 * @param file The file `localtime` is to lead to: a named zone's
 *        (`NamedZone::next_file` in `core/network/named_zone.hpp`) or a fixed
 *        zone's (`FactsOf()`); one without a name where the zone has none.
 * @return `NextZoneChange::kSet` once `localtime` leads to the file;
 *         `NextZoneChange::kLeftToNextstep` with the switch off;
 *         `NextZoneChange::kNoZoneFile` where the file is not there or holds
 *         other bytes; `NextZoneChange::kNotSet` otherwise.
 */
[[nodiscard]] NextZoneChange SetNextZone(ImageStorage &image, bool applied, const ZoneFileFacts &file);

}  // namespace prvsly::next

#endif  // PRVSLY_CORE_NEXT_NEXT_ZONE_HPP_
