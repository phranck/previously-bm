/**
 * @file next_zone.hpp
 * @brief Writes a time zone into NeXTSTEP's `localtime` on a disk image, but
 *        only while that file is still the image's own.
 *
 * NeXTSTEP reads its zone from `/private/etc/zoneinfo/localtime`, which is a
 * hard link to one of the zone files beside it. A fresh NeXTSTEP links it to
 * `US/Pacific`, the zone NeXTSTEP's Preferences start from. Choosing a zone in
 * Preferences runs `/usr/lib/Preferences/set_time_zone`, which unlinks
 * `localtime` and links the chosen zone's file in its place. So `localtime`
 * is the image's own file exactly while it is the same file as `US/Pacific`,
 * and a zone chosen in NeXTSTEP makes it another file. `WriteNextZone()`
 * writes only in the first case, so a zone chosen in NeXTSTEP stays. Pure
 * computation over an `ImageStorage` (`next_ufs.hpp`), so
 * `core/next/next_zone_test.cpp` tests it on the host.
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

/// The zone file a fresh NeXTSTEP links `localtime` to, and the zone its
/// Preferences start from: `"/private/etc/zoneinfo/US/Pacific"`.
inline constexpr const char *kNextImageZonePath = "/private/etc/zoneinfo/US/Pacific";

/** @brief What `WriteNextZone()` did with a disk image. */
enum class NextZoneWrite {
  /// The zone is in `localtime` now.
  kWritten,
  /// `localtime` is another file than `US/Pacific`: a zone was chosen in
  /// NeXTSTEP, and the image is left as it was.
  kChosenInNextstep,
  /// The image has no `localtime` or no `US/Pacific` that `FindNextFile()`
  /// finds, `localtime` is shorter than the zone, or the write failed.
  kNotWritten,
};

/**
 * @brief Writes a zone file over the contents of the image's `localtime`,
 *        while `localtime` is the same file as `US/Pacific`.
 *
 * The file's bytes after the zone are left as they were, since the zone file
 * says how long it is, and so is its size: no inode, block map or directory
 * changes. Because `localtime` and `US/Pacific` are one file then, the zone
 * is in `US/Pacific` as well, and it stays the image's own file for the next
 * call.
 *
 * @param image The disk image.
 * @param zone The zone file's bytes (`NextZoneFile()` in
 *        `core/network/time_zone.hpp`).
 * @return `NextZoneWrite::kWritten` once the zone is in `localtime`;
 *         `NextZoneWrite::kChosenInNextstep` where `localtime` is another
 *         file than `US/Pacific`, with nothing written;
 *         `NextZoneWrite::kNotWritten` otherwise.
 */
[[nodiscard]] NextZoneWrite WriteNextZone(ImageStorage &image, std::span<const std::byte> zone);

}  // namespace prvsly::next

#endif  // PRVSLY_CORE_NEXT_NEXT_ZONE_HPP_
