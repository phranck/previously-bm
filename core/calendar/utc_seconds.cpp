/**
 * @file utc_seconds.cpp
 * @brief The seconds since 1970 of a time in UTC: see `utc_seconds.hpp`.
 *
 * The calendar is C++20's (`std::chrono::sys_days`), which counts the days
 * of the proleptic Gregorian calendar from 1970.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/calendar/utc_seconds.hpp"

#include <chrono>

namespace prvsly {

namespace {

/// The year `tm_year` counts from: `1900`, as `std::tm` defines it.
constexpr std::int64_t kTmYearBase = 1900;
/// The months a year has: `12`. A `tm_mon` of `12` or more carries whole
/// years into the year by it, and one below `0` borrows them.
constexpr std::int64_t kMonthsPerYear = 12;
/// The first year `std::chrono::year` holds: `-32767`. `UtcSeconds()`
/// returns `std::nullopt` for any year before it.
constexpr std::int64_t kFirstYear = -32767;
/// The last year `std::chrono::year` holds: `32767`. `UtcSeconds()` returns
/// `std::nullopt` for any year after it.
constexpr std::int64_t kLastYear = 32767;

}  // namespace

std::optional<std::int64_t> UtcSeconds(const std::tm &time) {
  // The months are carried into the year before the year's range is checked;
  // the division rounds down, so month `-1` is December of the year before.
  const std::int64_t months = (static_cast<std::int64_t>(time.tm_year) * kMonthsPerYear) + time.tm_mon;
  std::int64_t years = months / kMonthsPerYear;
  if (months % kMonthsPerYear < 0) {
    --years;
  }
  const std::int64_t month_of_year = months - (years * kMonthsPerYear);
  const std::int64_t year = years + kTmYearBase;
  if (year < kFirstYear || year > kLastYear) {
    return std::nullopt;
  }
  const std::chrono::sys_days first_of_month{std::chrono::year{static_cast<int>(year)} /
                                             std::chrono::month{static_cast<unsigned>(month_of_year + 1)} /
                                             std::chrono::day{1}};
  const auto moment = first_of_month + std::chrono::days{static_cast<std::int64_t>(time.tm_mday) - 1} +
                      std::chrono::hours{time.tm_hour} + std::chrono::minutes{time.tm_min} +
                      std::chrono::seconds{time.tm_sec};
  return std::chrono::duration_cast<std::chrono::seconds>(moment.time_since_epoch()).count();
}

}  // namespace prvsly
