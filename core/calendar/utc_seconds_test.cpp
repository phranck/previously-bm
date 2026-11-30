//
// utc_seconds_test.cpp
//
// Tests the seconds since 1970 of a time in UTC (core/calendar/utc_seconds.hpp):
// known dates give their seconds, a year out of range is refused, the time
// given is left as it is, and across two centuries, with every field below,
// on and beyond its range, the seconds are the host's own timegm()'s.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/calendar/utc_seconds.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <optional>

namespace {

using prvsly::test::Check;

/// tm_year counts from this year.
constexpr int kTmYearBase = 1900;
/// The first year the comparison with the host's timegm() covers. macOS's
/// answers -1 for some times before 1900 (1899-12-31 23:59:59 among them),
/// and the months and days before this year's first reach back two years.
constexpr int kFirstYear = 1904;
/// The year after its last.
constexpr int kEndYear = 2100;
/// The years between two the comparison covers.
constexpr int kYearStep = 7;
/// The first month the comparison gives, a year and a month before January.
constexpr int kFirstMonth = -13;
/// The month after its last, a year and two months after December.
constexpr int kEndMonth = 26;

/**
 * @brief A date and time in UTC as struct tm holds it.
 * @param year The year.
 * @param month The month, 1 for January.
 * @param day The day of the month.
 * @param hour The hour.
 * @param minute The minute.
 * @param second The second.
 * @return The struct tm.
 */
std::tm Time(int year, int month, int day, int hour, int minute, int second) {
  std::tm time{};
  time.tm_year = year - kTmYearBase;
  time.tm_mon = month - 1;
  time.tm_mday = day;
  time.tm_hour = hour;
  time.tm_min = minute;
  time.tm_sec = second;
  return time;
}

/**
 * @brief Whether a time gives the seconds expected.
 * @param time The time.
 * @param seconds The seconds.
 * @return True if it does.
 */
bool Gives(const std::tm &time, std::int64_t seconds) {
  const std::optional<std::int64_t> found = prvsly::UtcSeconds(time);
  return found.has_value() && *found == seconds;
}

void TestKnownDates() {
  const char *name = "known dates";
  Check(Gives(Time(1970, 1, 1, 0, 0, 0), 1), name, "1970's first second is 0");
  Check(Gives(Time(2026, 10, 30, 5, 58, 37), 1793339917), name, "a time NTP gave next5");
  Check(Gives(Time(2024, 2, 29, 0, 0, 0), 1709164800), name, "a leap day");
  Check(Gives(Time(1969, 12, 31, 23, 59, 59), -1), name, "the second before 1970 is -1");
  Check(Gives(Time(1899, 12, 31, 23, 59, 59), -2208988801), name, "the second before 1900");
  Check(Gives(Time(1900, 0, 1, 0, 0, 0), -2211667200), name, "month 0 of 1900 is December 1899");
  Check(Gives(Time(1600, 2, 29, 12, 0, 0), -11670955200), name, "a leap day four centuries back");
  Check(Gives(Time(1999, 13, 1, 0, 0, 0), 946684800), name, "month 13 is January of the next year");
  Check(Gives(Time(2000, 0, 1, 0, 0, 0), 944006400), name, "month 0 is December of the year before");
  Check(Gives(Time(2000, 1, 0, 24, 0, 0), 946684800), name, "day 0 at hour 24 is the month's first day");
}

void TestRange() {
  const char *name = "range";
  Check(!prvsly::UtcSeconds(Time(32768, 1, 1, 0, 0, 0)) && !prvsly::UtcSeconds(Time(-32768, 1, 1, 0, 0, 0)), name,
        "a year beyond -32767 to 32767 is refused");
  Check(!prvsly::UtcSeconds(Time(32767, 13, 1, 0, 0, 0)), name, "and one the months carry beyond it");
  Check(prvsly::UtcSeconds(Time(32767, 12, 31, 23, 59, 59)).has_value(), name, "32767's last second is not");
}

void TestUnchanged() {
  const char *name = "unchanged";
  const std::tm time = Time(2000, 14, -3, 30, 61, 75);
  std::tm copy = time;
  (void)prvsly::UtcSeconds(copy);
  Check(copy.tm_year == time.tm_year && copy.tm_mon == time.tm_mon && copy.tm_mday == time.tm_mday &&
            copy.tm_hour == time.tm_hour && copy.tm_min == time.tm_min && copy.tm_sec == time.tm_sec,
        name, "the time given is left as it is");
}

/**
 * @brief Compares every date of the sweep with the host's `timegm()`, each at
 *        the next of the time of day's combinations in turn.
 *
 * `UtcSeconds()` adds the day, hour, minute and second to the first of the
 * month, so each combination of the time of day needs no date of its own:
 * taken in turn, every combination meets more than a hundred dates of
 * different years and months. `timegm()` is what takes the time here, as
 * macOS's searches for the seconds of each time.
 */
void TestAgainstHost() {
  const char *name = "against the host";
  constexpr std::array kDays{-31, 0, 1, 15, 28, 29, 30, 31, 32, 60};
  constexpr std::array kHours{-1, 0, 23, 24};
  constexpr std::array kMinutes{-1, 0, 59, 60};
  constexpr std::array kSeconds{-1, 0, 59, 60, 61};
  long differences = 0;
  long compared = 0;
  std::size_t turn = 0;
  for (int year = kFirstYear; year < kEndYear; year += kYearStep) {
    for (int month = kFirstMonth; month < kEndMonth; ++month) {
      for (const int day : kDays) {
        const int hour = kHours.at(turn % kHours.size());
        const int minute = kMinutes.at((turn / kHours.size()) % kMinutes.size());
        const int second = kSeconds.at((turn / (kHours.size() * kMinutes.size())) % kSeconds.size());
        ++turn;
        std::tm time = Time(year, month, day, hour, minute, second);
        const std::optional<std::int64_t> ours = prvsly::UtcSeconds(time);
        const std::time_t hosts = timegm(&time);  // normalizes TIME, which is not used again
        ++compared;
        if (!ours.has_value() || *ours != static_cast<std::int64_t>(hosts)) {
          ++differences;
        }
      }
    }
  }
  Check(compared > 0 && differences == 0, name, "every time gives the host's timegm()'s seconds");
}

}  // namespace

int main() {
  TestKnownDates();
  TestRange();
  TestUnchanged();
  TestAgainstHost();
  return prvsly::test::Finish();
}
