/**
 * @file named_zone.hpp
 * @brief One time zone the Control Board offers, as `time_zone_table.hpp` lists
 *        them: a city, the zone's name and POSIX rule, and NeXTSTEP 3.3's
 *        file that matches it best.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NETWORK_NAMED_ZONE_HPP_
#define PRVSLY_CORE_NETWORK_NAMED_ZONE_HPP_

#include <cstdint>
#include <string_view>

namespace prvsly {

/** @brief A time zone, by a city in it. */
struct NamedZone {
  /// The city the menu names the zone by, UTF-8, as `"Berlin"`; empty by
  /// default.
  std::string_view city{};
  /// The zone's name in tzdata, which the `timezone` setting holds, as
  /// `"Europe/Berlin"`; empty by default.
  std::string_view name{};
  /// The zone's rule as POSIX's `TZ` takes it, daylight saving included, as
  /// `"CET-1CEST,M3.5.0,M10.5.0/3"`: the footer of the zone's file in tzdata;
  /// empty by default.
  std::string_view rule{};
  /// The zone's standard offset, minutes east of UTC, without daylight
  /// saving; `0` by default.
  int standard_minutes = 0;
  /// The name of NeXTSTEP's file that shows the zone best, under
  /// `/private/etc/zoneinfo`, as `"CET"` or `"GMT+3"`; empty by default and
  /// where NeXTSTEP has none.
  std::string_view next_file{};
  /// That file's length in bytes as NeXTSTEP 3.3 ships it; `0` by default.
  std::uint32_t next_bytes = 0;
  /// Its CRC-32, as zlib's `crc32()` gives it; `0` by default.
  std::uint32_t next_crc = 0;
};

}  // namespace prvsly

#endif  // PRVSLY_CORE_NETWORK_NAMED_ZONE_HPP_
