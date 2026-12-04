/**
 * @file time_zone.cpp
 * @brief The time zone setting as the C library takes it: see
 *        `time_zone.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/network/time_zone.hpp"

#include "core/memory/big_endian.hpp"
#include "core/memory/span_at.hpp"
#include "core/numbers/whole_number.hpp"
#include "core/text/text_line.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <span>
#include <string_view>

namespace prvsly {

namespace {

/// Minutes after the hour below `kDecimalBase` take a leading zero, so they
/// always have two digits.
constexpr auto kTwoDigits = static_cast<unsigned>(kDecimalBase);
/// The zone's name before its offset: `"UTC"`.
constexpr std::string_view kUtc = "UTC";
/// Seconds in a minute: `60`. The zone file holds the offset in seconds.
constexpr std::int32_t kSecondsPerMinute = 60;
/// The abbreviation before the offset in a zone file: `"GMT"`, as the names
/// of NeXTSTEP's own `GMT-8` and `GMT+8` files go.
constexpr std::string_view kGmt = "GMT";
/// The reserved bytes a zone file starts with: `32`, all zero.
constexpr std::size_t kZoneReservedBytes = 32;
/// The bytes of one count or one offset in a zone file: `4`, big endian.
constexpr std::size_t kZoneNumberBytes = 4;
/// The zone file's count of transitions: `0`, the zone never changes. It is
/// the first count, after the reserved bytes.
constexpr std::uint32_t kZoneTransitions = 0;
/// The zone file's count of types: `1`, the one offset. It is the second
/// count.
constexpr std::uint32_t kZoneTypes = 1;
/// The bytes after the one type's offset: `2`, its daylight saving flag and
/// its abbreviation's index among the characters. Both are `0` in the file:
/// no daylight saving, and the abbreviation at the characters' start.
constexpr std::size_t kZoneTypeFlagBytes = 2;
/**
 * @brief The abbreviation of a zone, as `"GMT-0800"`.
 * @param minutes_east Minutes east of UTC, valid.
 * @return `"GMT"` for UTC itself; otherwise `"GMT"`, the sign and the hours
 *         and minutes in two digits each.
 */
TextLine ZoneAbbreviation(int minutes_east) {
  TextLine name;
  name << kGmt;
  if (minutes_east == 0) {
    return name;
  }
  const unsigned offset = static_cast<unsigned>(std::abs(minutes_east));
  const unsigned hours = offset / kMinutesPerHour;
  const unsigned minutes = offset % kMinutesPerHour;
  name << (minutes_east > 0 ? '+' : '-');
  if (hours < kTwoDigits) {
    name << '0';
  }
  name << hours;
  if (minutes < kTwoDigits) {
    name << '0';
  }
  return name << minutes;
}

/// Seconds in an hour and in a day.
constexpr std::int64_t kSecondsPerHour = std::int64_t{kSecondsPerMinute} * kMinutesPerHour;
constexpr std::int64_t kSecondsPerDay = 24 * kSecondsPerHour;  ///< As `kSecondsPerHour`.
/// `std::tm::tm_year` counts from `1900`.
constexpr std::int64_t kTmFirstYear = 1900;
/// The days of the proleptic Gregorian calendar's 400 years: `146097`, after
/// which its days of the week and its leap years repeat.
constexpr std::int64_t kDaysPerEra = 146097;
/// The years of an era: `400`.
constexpr std::int64_t kYearsPerEra = 400;
/// The days of a year that is no leap year: `365`.
constexpr std::int64_t kDaysPerYear = 365;
/// Every fourth year is a leap year, but every hundredth not, unless it is a
/// four hundredth (`kYearsPerEra`).
constexpr std::int64_t kLeapEvery = 4;
constexpr std::int64_t kNoLeapEvery = 100;  ///< As `kLeapEvery`.
/// The months before March, the start of the year the days are counted in, so
/// the leap day ends it: `2`.
constexpr std::int64_t kMonthsBeforeMarch = 2;
/// The months of a year.
constexpr std::int64_t kMonthsPerYear = 12;
/// The days from the 1st of March to the 1st of a month `months` after it are
/// `(kMonthDaysFactor * months + kMonthDaysOffset) / kMonthDaysDivisor`, the
/// months of 31 and 30 days alternating as they do from March.
constexpr std::int64_t kMonthDaysFactor = 153;
constexpr std::int64_t kMonthDaysOffset = 2;   ///< As `kMonthDaysFactor`.
constexpr std::int64_t kMonthDaysDivisor = 5;  ///< As `kMonthDaysFactor`.
/// The days from 0000-03-01 to 1970-01-01: `719468`.
constexpr std::int64_t kDaysTo1970 = 719468;

/**
 * @brief The days from 1970-01-01 to a day of the proleptic Gregorian
 *        calendar, after Howard Hinnant's `days_from_civil`.
 * @param local The day: its year, month and day of the month.
 * @return The days, negative before 1970.
 */
std::int64_t DaysSince1970(const std::tm &local) {
  const std::int64_t month = std::int64_t{local.tm_mon} + 1;
  const std::int64_t year = std::int64_t{local.tm_year} + kTmFirstYear - (month <= kMonthsBeforeMarch ? 1 : 0);
  const std::int64_t era = (year >= 0 ? year : year - (kYearsPerEra - 1)) / kYearsPerEra;
  const std::int64_t year_of_era = year - (era * kYearsPerEra);
  const std::int64_t months_from_march = (month + (month > kMonthsBeforeMarch ? -(kMonthsBeforeMarch + 1) : kMonthsPerYear - kMonthsBeforeMarch - 1));
  const std::int64_t day_of_year = ((kMonthDaysFactor * months_from_march) + kMonthDaysOffset) / kMonthDaysDivisor + local.tm_mday - 1;
  const std::int64_t day_of_era =
      (year_of_era * kDaysPerYear) + (year_of_era / kLeapEvery) - (year_of_era / kNoLeapEvery) + day_of_year;
  return (era * kDaysPerEra) + day_of_era - kDaysTo1970;
}

/**
 * @brief Copies a name and its NUL.
 * @param text The name.
 * @param out Where it goes, any size.
 * @return The name's length; `0` if it doesn't fit with its NUL.
 */
std::size_t CopyName(std::string_view text, std::span<char> out) {
  if (text.size() >= out.size()) {
    return 0;
  }
  std::copy(text.begin(), text.end(), out.begin());
  At(out, text.size()) = '\0';
  return text.size();
}

}  // namespace

bool TimeZoneValid(int minutes_east) { return std::abs(minutes_east) < kTimeZoneMinutesLimit; }

TimeZoneSetting ReadTimeZone(std::string_view text) {
  const auto named = std::ranges::find(kNamedZones, text, &NamedZone::name);
  if (named != kNamedZones.end()) {
    return {.named = static_cast<std::size_t>(named - kNamedZones.begin())};
  }
  const std::optional<int> minutes = WholeNumber<int>(text);
  if (minutes && *minutes != 0 && TimeZoneValid(*minutes)) {
    return {.named = std::nullopt, .fixed_minutes = *minutes};
  }
  return {};
}

std::size_t TimeZoneRule(const TimeZoneSetting &zone, std::span<char> out) {
  if (!zone.named) {
    return PosixTimeZone(zone.fixed_minutes, out);
  }
  if (*zone.named >= kNamedZones.size()) {
    return 0;
  }
  return CopyName(At(std::span{kNamedZones}, *zone.named).rule, out);
}

int LocalMinutesEast(const std::tm &local, std::int64_t utc_seconds) {
  const std::int64_t local_seconds = (DaysSince1970(local) * kSecondsPerDay) + (std::int64_t{local.tm_hour} * kSecondsPerHour) +
                                     (std::int64_t{local.tm_min} * kSecondsPerMinute) + local.tm_sec;
  return static_cast<int>((local_seconds - utc_seconds) / kSecondsPerMinute);
}

std::size_t PosixTimeZone(int minutes_east, std::span<char> out) {
  if (!TimeZoneValid(minutes_east)) {
    return 0;
  }
  const unsigned offset = static_cast<unsigned>(std::abs(minutes_east));
  const unsigned minutes = offset % kMinutesPerHour;
  TextLine name;
  // POSIX counts west of UTC as positive.
  name << kUtc << (minutes_east > 0 ? '-' : '+') << offset / kMinutesPerHour << ':';
  if (minutes < kTwoDigits) {
    name << '0';
  }
  name << minutes;
  return CopyName(name.View(), out);
}

std::size_t NextZoneName(int minutes_east, std::span<char> out) {
  if (!TimeZoneValid(minutes_east) || minutes_east % static_cast<int>(kMinutesPerHour) != 0) {
    return 0;
  }
  TextLine name;
  name << kGmt;
  if (minutes_east != 0) {
    name << (minutes_east > 0 ? '+' : '-') << static_cast<unsigned>(std::abs(minutes_east)) / kMinutesPerHour;
  }
  return CopyName(name.View(), out);
}

std::size_t NextZoneFile(int minutes_east, std::span<std::byte> out) {
  if (!TimeZoneValid(minutes_east)) {
    return 0;
  }
  const TextLine abbreviation = ZoneAbbreviation(minutes_east);
  const std::string_view text = abbreviation.View();
  const std::size_t characters = text.size() + 1;  // with its NUL
  const std::size_t types_place = kZoneReservedBytes + kZoneNumberBytes;
  const std::size_t characters_place = types_place + kZoneNumberBytes;
  const std::size_t offset_place = characters_place + kZoneNumberBytes;
  const std::size_t flags_place = offset_place + kZoneNumberBytes;
  const std::size_t text_place = flags_place + kZoneTypeFlagBytes;
  const std::size_t length = text_place + characters;
  if (length > out.size()) {
    return 0;
  }
  const std::span<std::byte> file = out.first(length);
  std::ranges::fill(file, std::byte{0});
  StoreBigEndian(file, kZoneReservedBytes, kZoneTransitions);
  StoreBigEndian(file, types_place, kZoneTypes);
  StoreBigEndian(file, characters_place, static_cast<std::uint32_t>(characters));
  StoreBigEndian(file, offset_place, static_cast<std::uint32_t>(minutes_east * kSecondsPerMinute));
  std::ranges::transform(text, file.subspan(text_place).begin(),
                         [](char character) { return static_cast<std::byte>(character); });
  return length;
}

}  // namespace prvsly
