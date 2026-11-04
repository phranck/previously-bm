/**
 * @file utc_seconds.hpp
 * @brief The seconds since 1970 that a date and time in UTC stand for.
 *
 * What `timegm()` computes, which the C library on the Pi lacks
 * (`boards/raspberry-pi/posix/posix.cpp` has it from here). Pure computation,
 * so `core/calendar/utc_seconds_test.cpp` tests it on the host, against the
 * host's own `timegm()`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_CALENDAR_UTC_SECONDS_HPP_
#define PRVSLY_CORE_CALENDAR_UTC_SECONDS_HPP_

#include <cstdint>
#include <ctime>
#include <optional>

namespace prvsly {

/**
 * @brief The seconds since 1970-01-01 00:00:00 UTC of a date and time in UTC.
 *
 * Fields outside their range count on into the next field, as `timegm()`
 * has it: month `12` is January of the next year, day `0` the last day of
 * the month before, second `60` the next minute's first. `tm_wday`, `tm_yday`
 * and `tm_isdst` are not read, and @p time is left as it is.
 *
 * On the Pi, `timegm()` returns what this returns, and `-1` with `errno` set
 * to `EOVERFLOW` where this returns `std::nullopt`
 * (`boards/raspberry-pi/posix/posix.cpp`). Previous sets the emulated NeXT's
 * clock through it when NeXTSTEP writes the time into the clock chip
 * (`Timing_SetUnixTimeStruct` in `third_party/previous/src/timing.c`, called
 * from `rtcnvram.c`), and when it moves a start time outside the years the
 * NeXT can count to one inside them (`Timing_CheckUnixTime`).
 *
 * @param time Any date and time. `tm_year` counts from 1900, `tm_mon` from
 *        `0` for January, `tm_mday` from `1`, and `tm_hour`, `tm_min` and
 *        `tm_sec` from `0`. A field outside its range counts on into the
 *        next, as above.
 * @return The seconds, negative before 1970. `std::nullopt` where the year,
 *         with the months carried into it, lies outside `-32767` to `32767`,
 *         the years `std::chrono::year` holds.
 */
[[nodiscard]] std::optional<std::int64_t> UtcSeconds(const std::tm &time);

}  // namespace prvsly

#endif  // PRVSLY_CORE_CALENDAR_UTC_SECONDS_HPP_
