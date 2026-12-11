/**
 * @file time_zone.hpp
 * @brief The time zone setting as the C library takes it, and as NeXTSTEP's
 *        zone file holds it.
 *
 * The settings keep the time zone as the name of a zone in tzdata, as
 * `"Europe/Berlin"` (`PRVSLY_SETTING_TIMEZONE` in `core/settings/settings.h`),
 * one of the cities the Control Board offers (`kNamedZones` in
 * `time_zone_table.hpp`). A whole number of minutes east of UTC, which the
 * setting held before, still reads as a fixed zone of that offset
 * (`ReadTimeZone()`). The C library's `localtime()` reads the zone from `TZ`,
 * in POSIX's form with its daylight saving (`TimeZoneRule()`), whose sign is
 * the other way round: UTC+1 is `"UTC-1:00"`. The Pi sets both its clocks'
 * zone from it as the network starts (`SetTimeZone` in
 * `boards/raspberry-pi/network/clock.cpp`, called by `StartNetwork` in
 * `link.cpp`). NeXTSTEP shows the time in the zone of its own file, which
 * the emulator points at NeXTSTEP's own file of the zone as the NeXT starts,
 * while the switch `timezone_nextstep` is on (`NamedZone::next_file`,
 * `NextZoneName()`, `NextZoneFile()`,
 * `emulator/previous/machine/guest_zone.cpp`). Pure computation, so
 * `core/network/time_zone_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NETWORK_TIME_ZONE_HPP_
#define PRVSLY_CORE_NETWORK_TIME_ZONE_HPP_

#include "core/network/time_zone_table.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly {

/// Minutes in an hour: `60`. A fixed zone's name gives the offset's hours
/// and its minutes past them.
inline constexpr unsigned kMinutesPerHour = 60;

/// The most minutes a time zone may lie from UTC, either way, less one:
/// `1440`, so `-1439` to `1439` can be set. Circle's `CTimer::SetTimeZone()`
/// takes no more. A zone outside it makes the Pi log that it cannot set the
/// time zone, and neither clock's zone changes (`SetTimeZone` in
/// `boards/raspberry-pi/network/clock.cpp`).
inline constexpr int kTimeZoneMinutesLimit = 24 * 60;

/**
 * @brief Whether a time zone can be set.
 * @param minutes_east Minutes east of UTC, any.
 * @return `true` if it lies less than `kTimeZoneMinutesLimit` from UTC,
 *         `false` otherwise.
 */
[[nodiscard]] bool TimeZoneValid(int minutes_east);

/**
 * @brief A time zone as POSIX's `TZ` names it: `"UTC-1:00"` for an hour
 *        east.
 *
 * The Pi sets `TZ` to it (`SetTimeZone` in
 * `boards/raspberry-pi/network/clock.cpp`), from which the C library's
 * local time follows.
 *
 * @param minutes_east Minutes east of UTC, any; one that isn't
 *        `TimeZoneValid()` gives no name.
 * @param out Where the name and its NUL go, any size; the longest name,
 *        `"UTC-23:59"`, needs `10` bytes.
 * @return The name's length, from `8` to `9`; `0` if the zone isn't valid
 *         or the name doesn't fit.
 */
std::size_t PosixTimeZone(int minutes_east, std::span<char> out);

/// The most bytes `PosixTimeZone()` writes: `10`, for `"UTC-23:59"` with its
/// NUL.
inline constexpr std::size_t kPosixTimeZoneBytesMax = 10;

/** @brief The zone the `timezone` setting names. */
struct TimeZoneSetting {
  /// The zone's place among `kNamedZones`; none for a fixed zone, whose
  /// offset `fixed_minutes` holds. UTC, `kUtcZone`, by default.
  std::optional<std::size_t> named = kUtcZone;
  /// A fixed zone's offset, minutes east of UTC, `TimeZoneValid()` and not
  /// `0`; `0` by default and for a named zone.
  int fixed_minutes = 0;
};

/**
 * @brief The zone a `timezone` setting names.
 * @param text The setting's value, any.
 * @return The named zone whose name it is, byte for byte; for a whole number
 *         of minutes east of UTC that is `TimeZoneValid()`, the fixed zone of
 *         that offset, and UTC itself, `kUtcZone`, for `0`; UTC for anything
 *         else, an empty text included.
 */
[[nodiscard]] TimeZoneSetting ReadTimeZone(std::string_view text);

/**
 * @brief The most bytes `TimeZoneRule()` writes, the NUL included.
 * @return The longest of `kNamedZones`' rules and its NUL, or
 *         `kPosixTimeZoneBytesMax` where that is longer.
 */
consteval std::size_t TimeZoneRuleBytesMax() {
  std::size_t longest = kPosixTimeZoneBytesMax;
  for (const NamedZone &zone : kNamedZones) {
    longest = std::max(longest, zone.rule.size() + 1);
  }
  return longest;
}

/// Room for every rule `TimeZoneRule()` writes and its NUL.
inline constexpr std::size_t kTimeZoneRuleBytesMax = TimeZoneRuleBytesMax();

/**
 * @brief A zone as POSIX's `TZ` takes it, which the Pi sets `TZ` to
 *        (`SetTimeZone` in `boards/raspberry-pi/network/clock.cpp`).
 * @param zone The zone.
 * @param out Where the rule and its NUL go, any size;
 *        `kTimeZoneRuleBytesMax` bytes hold every rule.
 * @return The rule's length: a named zone's `NamedZone::rule`, a fixed
 *         zone's `PosixTimeZone()`; `0` where it doesn't fit, or the zone is
 *         neither.
 */
std::size_t TimeZoneRule(const TimeZoneSetting &zone, std::span<char> out);

/**
 * @brief How far a local time lies east of UTC.
 *
 * Circle's clock takes the zone as a fixed offset
 * (`CTimer::SetTimeZone()`), which the Pi sets to the offset of the moment
 * from the C library's `localtime()` and sets anew as the time comes from
 * NTP, so it follows daylight saving.
 *
 * @param local The local time `localtime()` gave for @p utc_seconds.
 * @param utc_seconds The moment, seconds since 1970-01-01 00:00 UTC.
 * @return Minutes east of UTC, rounded toward zero.
 */
[[nodiscard]] int LocalMinutesEast(const std::tm &local, std::int64_t utc_seconds);

/// The most bytes `NextZoneName()` writes: `7`, for `"GMT+23"` with its NUL.
inline constexpr std::size_t kNextZoneNameBytesMax = 7;

/**
 * @brief The name of NeXTSTEP's own zone file for a zone, in
 *        `/private/etc/zoneinfo`: `"GMT"` for UTC itself, `"GMT+1"` for an
 *        hour east, `"GMT-8"` for eight hours west.
 *
 * NeXTSTEP 3.3 has such a file for UTC and for every whole hour from UTC-12
 * to UTC+13, and each holds byte for byte what `NextZoneFile()` makes for its
 * zone. A zone with minutes past the hour has no name. Whether a disk has the
 * file is for the caller to find out.
 *
 * @param minutes_east Minutes east of UTC, any.
 * @param out Where the name and its NUL go, any size; `kNextZoneNameBytesMax`
 *        bytes hold every name.
 * @return The name's length, from `3` to `6`; `0` if the zone isn't
 *         `TimeZoneValid()`, has minutes past the hour, or the name doesn't
 *         fit.
 */
std::size_t NextZoneName(int minutes_east, std::span<char> out);

/// The most bytes a zone file of NeXTSTEP's takes: `59`, for a zone whose
/// abbreviation is `"GMT+HHMM"` with its NUL. The zone `GMT` itself takes
/// `54`.
inline constexpr std::size_t kNextZoneFileBytesMax = 59;

/**
 * @brief A time zone as a zone file of NeXTSTEP's, the fixed zone of a
 *        constant offset from UTC without daylight saving.
 *
 * NeXTSTEP reads its zone from `/private/etc/zoneinfo/localtime`. The file
 * is the old `tzfile` format without a magic number: 32 reserved bytes of
 * zero; the counts of transitions, of types and of abbreviation characters
 * as big-endian 32-bit numbers; for the one type the offset in seconds east
 * of UTC as a big-endian signed 32-bit number, then a byte of zero for no
 * daylight saving and a byte of zero for the abbreviation's place; and the
 * abbreviation with its NUL. It is the shape of NeXTSTEP's own `GMT-8` and
 * `GMT+8` files, which a zone with an hour or a half hour, or a quarter,
 * takes as well.
 *
 * @param minutes_east Minutes east of UTC, any; one that isn't
 *        `TimeZoneValid()` gives no file.
 * @param out Where the file goes, any size; `kNextZoneFileBytesMax` bytes
 *        hold every file.
 * @return The file's length, from `54` to `kNextZoneFileBytesMax`: `54` for
 *         UTC itself, whose abbreviation is `"GMT"`, and otherwise the
 *         abbreviation `"GMT"`, the sign of the offset and its hours and
 *         minutes in four digits, as `"GMT-0800"`. `0` if the zone isn't
 *         valid or the file doesn't fit.
 */
std::size_t NextZoneFile(int minutes_east, std::span<std::byte> out);

}  // namespace prvsly

#endif  // PRVSLY_CORE_NETWORK_TIME_ZONE_HPP_
