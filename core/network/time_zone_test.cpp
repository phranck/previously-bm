//
// time_zone_test.cpp
//
// Tests the time zone as POSIX's TZ names it (core/network/time_zone.hpp):
// east of UTC with a minus, west with a plus, minutes in two digits, the
// zones Circle can't set refused, and a name that doesn't fit cut off
// rather than written past its buffer. And the zone file of NeXTSTEP's: the
// very bytes of its own GMT-8, the offset and the abbreviation of other
// zones, and the files refused. And the names of NeXTSTEP's own zone files.
// And the setting as it names a zone of the table or, as it did before, a
// fixed offset; each zone's rule, which the host's C library reads with its
// daylight saving as the Pi's does; the table in its order; and how far a
// local time lies east of UTC.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/network/time_zone.hpp"
#include "core/testing/check.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <ctime>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>

namespace {

using prvsly::test::Check;

/// A buffer for every name these tests write.
constexpr std::size_t kNameBytes = 16;

/**
 * @brief A zone's name, or what came back for one that isn't valid.
 * @param minutes_east Minutes east of UTC.
 * @param out Where the name goes.
 * @return The name, or "" if PosixTimeZone() gave 0.
 */
std::string_view Name(int minutes_east, std::array<char, kNameBytes> &out) {
  return prvsly::PosixTimeZone(minutes_east, out) == 0 ? std::string_view{} : std::string_view{out.data()};
}

void TestNames() {
  const char *name = "names";
  std::array<char, kNameBytes> out{};
  Check(Name(60, out) == "UTC-1:00" && Name(-300, out) == "UTC+5:00", name, "an hour east is -1, five hours west +5");
  Check(Name(330, out) == "UTC-5:30" && Name(-570, out) == "UTC+9:30", name, "half hours");
  Check(Name(0, out) == "UTC+0:00" && Name(5, out) == "UTC-0:05", name, "UTC itself, and minutes below ten with a zero");
  Check(Name(14 * 60, out) == "UTC-14:00" && Name(-12 * 60, out) == "UTC+12:00", name, "the furthest zones there are, UTC+14 and UTC-12");
}

void TestLimits() {
  const char *name = "limits";
  std::array<char, kNameBytes> out{};
  Check(prvsly::TimeZoneValid(24 * 60 - 1) && prvsly::TimeZoneValid(-(24 * 60 - 1)), name, "a minute short of a day either way");
  Check(!prvsly::TimeZoneValid(24 * 60) && !prvsly::TimeZoneValid(-24 * 60) && Name(24 * 60, out).empty(), name,
        "a whole day isn't, and gets no name");
  std::array<char, 8> tiny{};
  Check(prvsly::PosixTimeZone(60, tiny) == 0 && prvsly::PosixTimeZone(0, std::span<char>{tiny}.first(7)) == 0, name,
        "a name that doesn't fit with its NUL gives 0");
  std::array<char, 9> exact{};
  Check(prvsly::PosixTimeZone(60, exact) == 8, name, "eight characters and a NUL fit nine bytes");
}

/// The bytes of NeXTSTEP's own `GMT-8` file after its 32 reserved bytes, read
/// from the disk image of NeXTSTEP 3.3: three counts (no transitions, one
/// type, nine characters), the type (`-28800` seconds, no daylight saving,
/// the first abbreviation), and the characters.
constexpr std::array<unsigned char, 27> kGmtMinus8Tail{0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x09, 0xFF, 0xFF,
                                                        0x8F, 0x80, 0x00, 0x00, 'G',  'M',  'T',  '-',  '0',  '8',  '0',  '0',  0x00};
/// The reserved bytes before them.
constexpr std::size_t kReservedBytes = 32;
/// The length of NeXTSTEP's own `GMT` file, read from the same image.
constexpr std::size_t kGmtFileBytes = 54;

/**
 * @brief A zone's file.
 * @param minutes_east Minutes east of UTC.
 * @param file Where it goes.
 * @return Its bytes: none where `NextZoneFile()` gave 0.
 */
std::span<const std::byte> ZoneFile(int minutes_east, std::array<std::byte, prvsly::kNextZoneFileBytesMax> &file) {
  return std::span<const std::byte>{file}.first(prvsly::NextZoneFile(minutes_east, file));
}

/**
 * @brief The characters a zone file ends with, up to their NUL.
 * @param zone The file, from `ZoneFile()`.
 * @return The abbreviation; empty for no file.
 */
std::string_view Abbreviation(std::span<const std::byte> zone) {
  constexpr std::size_t kTextPlace = 50;
  return zone.empty() ? std::string_view{} : std::string_view{reinterpret_cast<const char *>(zone.data()) + kTextPlace};  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the file's characters, NUL-ended by NextZoneFile()
}

/**
 * @brief The offset a zone file holds.
 * @param zone The file, with its offset at byte 44.
 * @return Seconds east of UTC.
 */
int Offset(std::span<const std::byte> zone) {
  constexpr std::size_t kOffsetPlace = 44;
  std::uint32_t value = 0;
  for (std::size_t index = 0; index < 4; ++index) {
    value = (value << 8) | std::to_integer<std::uint32_t>(zone[kOffsetPlace + index]);  // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): a test reads a file it checked the size of
  }
  return static_cast<int>(value);
}

void TestNextZoneFile() {
  const char *name = "next zone file";
  std::array<std::byte, prvsly::kNextZoneFileBytesMax> file{};
  const std::span<const std::byte> minus8 = ZoneFile(-8 * 60, file);
  bool same = minus8.size() == kReservedBytes + kGmtMinus8Tail.size();
  for (std::size_t index = 0; same && index < minus8.size(); ++index) {
    const unsigned char expected = index < kReservedBytes ? 0 : kGmtMinus8Tail[index - kReservedBytes];  // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): index is below the size checked above
    same = std::to_integer<unsigned char>(minus8[index]) == expected;  // NOLINT(cppcoreguidelines-pro-bounds-avoid-unchecked-container-access): as above
  }
  Check(same, name, "UTC-8 is the very file NeXTSTEP's GMT-8 is, byte for byte");
  std::array<std::byte, prvsly::kNextZoneFileBytesMax> plus_file{};
  const std::span<const std::byte> plus8 = ZoneFile(8 * 60, plus_file);
  Check(plus8.size() == minus8.size() && Offset(plus8) == 8 * 3600 && Abbreviation(plus8) == "GMT+0800", name,
        "UTC+8 holds +28800 seconds and GMT+0800");
  std::array<std::byte, prvsly::kNextZoneFileBytesMax> half_file{};
  const std::span<const std::byte> half = ZoneFile(5 * 60 + 30, half_file);
  Check(half.size() == minus8.size() && Offset(half) == 19800 && Abbreviation(half) == "GMT+0530", name, "half hours: UTC+5:30");
  std::array<std::byte, prvsly::kNextZoneFileBytesMax> quarter_file{};
  const std::span<const std::byte> quarter = ZoneFile(-(3 * 60 + 45), quarter_file);
  Check(Offset(quarter) == -(3 * 3600 + 45 * 60) && Abbreviation(quarter) == "GMT-0345", name, "and quarters, west of UTC");
  std::array<std::byte, prvsly::kNextZoneFileBytesMax> utc_file{};
  const std::span<const std::byte> utc = ZoneFile(0, utc_file);
  Check(utc.size() == kGmtFileBytes && Offset(utc) == 0 && Abbreviation(utc) == "GMT", name,
        "UTC itself is the 54 bytes of GMT");
  std::array<std::byte, prvsly::kNextZoneFileBytesMax> limit_file{};
  Check(Abbreviation(ZoneFile(14 * 60, limit_file)) == "GMT+1400" && Abbreviation(ZoneFile(-12 * 60, limit_file)) == "GMT-1200", name,
        "the furthest zones there are, UTC+14 and UTC-12");
}

void TestNextZoneFileLimits() {
  const char *name = "next zone file limits";
  std::array<std::byte, prvsly::kNextZoneFileBytesMax> file{};
  Check(prvsly::NextZoneFile(24 * 60, file) == 0 && prvsly::NextZoneFile(-24 * 60, file) == 0, name, "a zone that isn't valid gets no file");
  Check(prvsly::NextZoneFile(60, std::span<std::byte>{file}.first(prvsly::kNextZoneFileBytesMax - 1)) == 0, name,
        "a file that doesn't fit gives 0");
  Check(prvsly::NextZoneFile(60, file) == prvsly::kNextZoneFileBytesMax, name, "the longest file is kNextZoneFileBytesMax");
}

/**
 * @brief The name of a zone's file, or what came back for one without.
 * @param minutes_east Minutes east of UTC.
 * @param out Where the name goes.
 * @return The name, or "" if NextZoneName() gave 0.
 */
std::string_view ZoneName(int minutes_east, std::array<char, kNameBytes> &out) {
  return prvsly::NextZoneName(minutes_east, out) == 0 ? std::string_view{} : std::string_view{out.data()};
}

void TestNextZoneName() {
  const char *name = "next zone name";
  std::array<char, kNameBytes> out{};
  Check(ZoneName(0, out) == "GMT" && ZoneName(60, out) == "GMT+1" && ZoneName(-8 * 60, out) == "GMT-8", name,
        "UTC is GMT, an hour east GMT+1, eight hours west GMT-8, as NeXTSTEP names its files");
  Check(ZoneName(-12 * 60, out) == "GMT-12" && ZoneName(14 * 60, out) == "GMT+14", name, "two digits at the furthest zones");
  Check(ZoneName(5 * 60 + 30, out).empty() && ZoneName(-(3 * 60 + 45), out).empty(), name, "a zone with minutes past the hour has no name");
  Check(ZoneName(24 * 60, out).empty(), name, "nor has a zone that isn't valid");
  std::array<char, prvsly::kNextZoneNameBytesMax> longest{};
  Check(prvsly::NextZoneName(-23 * 60, longest) == 6 && prvsly::NextZoneName(-23 * 60, std::span<char>{longest}.first(6)) == 0, name,
        "the longest name fits kNextZoneNameBytesMax, and a name that doesn't fit with its NUL gives 0");
}

/**
 * @brief The place of a city's zone among `kNamedZones`.
 * @param city The city.
 * @return Its place; the table's size where it has none.
 */
std::size_t ZoneOf(std::string_view city) {
  const auto found = std::ranges::find(prvsly::kNamedZones, city, &prvsly::NamedZone::city);
  return static_cast<std::size_t>(found - prvsly::kNamedZones.begin());
}

void TestReadTimeZone() {
  const char *name = "read time zone";
  const prvsly::TimeZoneSetting berlin = prvsly::ReadTimeZone("Europe/Berlin");
  Check(berlin.named == ZoneOf("Berlin") && berlin.fixed_minutes == 0, name, "a zone's name is that zone");
  const prvsly::TimeZoneSetting fixed = prvsly::ReadTimeZone("330");
  Check(!fixed.named && fixed.fixed_minutes == 330 && prvsly::ReadTimeZone("-60").fixed_minutes == -60, name,
        "minutes east, as the setting held before, are a fixed zone");
  Check(prvsly::ReadTimeZone("0").named == prvsly::kUtcZone, name, "0 is UTC itself");
  for (const std::string_view other : {"", "Mars/Olympus", "europe/berlin", "1440", "+60", "60 ", "Europe/Berlin "}) {
    Check(prvsly::ReadTimeZone(other).named == prvsly::kUtcZone, name, "anything else is UTC: an unknown name, a whole day, a sign or a blank");
  }
  Check(prvsly::kNamedZones.at(prvsly::kUtcZone).name == "Etc/UTC" && prvsly::TimeZoneSetting{}.named == prvsly::kUtcZone, name,
        "UTC is Etc/UTC, and the default");
}

void TestTable() {
  const char *name = "table";
  std::set<std::string_view> names;
  std::set<std::string_view> cities;
  bool west_to_east = true;
  bool files_known = true;
  for (std::size_t index = 0; index < prvsly::kNamedZones.size(); ++index) {
    const prvsly::NamedZone &zone = prvsly::kNamedZones.at(index);
    names.insert(zone.name);
    cities.insert(zone.city);
    west_to_east = west_to_east && (index == 0 || prvsly::kNamedZones.at(index - 1).standard_minutes <= zone.standard_minutes);
    files_known = files_known && zone.next_file.empty() == (zone.next_bytes == 0);
  }
  Check(names.size() == prvsly::kNamedZones.size() && cities.size() == prvsly::kNamedZones.size(), name, "each name and city once");
  Check(west_to_east, name, "west to east by the standard offset");
  Check(files_known, name, "a NeXTSTEP file has its length, and no file none");
  const prvsly::NamedZone &berlin = prvsly::kNamedZones.at(ZoneOf("Berlin"));
  Check(berlin.next_file == "CET" && prvsly::kNamedZones.at(ZoneOf("Tokyo")).next_file == "GMT+9" &&
            prvsly::kNamedZones.at(ZoneOf("Kolkata")).next_file.empty(),
        name, "Berlin takes NeXTSTEP's CET, Tokyo the fixed GMT+9, Kolkata's half hour none");
}

void TestRules() {
  const char *name = "rules";
  std::array<char, prvsly::kTimeZoneRuleBytesMax> out{};
  const std::size_t length = prvsly::TimeZoneRule(prvsly::ReadTimeZone("Europe/Berlin"), out);
  Check(std::string_view{out.data(), length} == "CET-1CEST,M3.5.0,M10.5.0/3", name, "Berlin's rule has its summer time");
  Check(prvsly::TimeZoneRule(prvsly::ReadTimeZone("330"), out) == 8 && std::string_view{out.data()} == "UTC-5:30", name,
        "a fixed zone's is PosixTimeZone()'s");
  bool every_fits = true;
  for (const prvsly::NamedZone &zone : prvsly::kNamedZones) {
    every_fits = every_fits && zone.rule.size() < prvsly::kTimeZoneRuleBytesMax;
  }
  Check(every_fits && prvsly::kTimeZoneRuleBytesMax >= prvsly::kPosixTimeZoneBytesMax, name, "kTimeZoneRuleBytesMax holds every rule");
  std::array<char, 4> tiny{};
  Check(prvsly::TimeZoneRule(prvsly::ReadTimeZone("Europe/Berlin"), tiny) == 0 &&
            prvsly::TimeZoneRule({.named = prvsly::kNamedZones.size()}, out) == 0,
        name, "a rule that doesn't fit, and a zone past the table, give 0");
}

/**
 * @brief The offset the host's C library gives a moment under a rule, as the
 *        Pi's does under the same `TZ`.
 * @param rule The rule.
 * @param utc_seconds The moment.
 * @param daylight Where whether it is daylight saving time goes.
 * @return Minutes east of UTC, by `LocalMinutesEast()`.
 */
int OffsetUnder(std::string_view rule, std::time_t utc_seconds, bool &daylight) {
  const std::string text{rule};
  setenv("TZ", text.c_str(), 1);  // NOLINT(concurrency-mt-unsafe): the test runs on one thread
  tzset();
  std::tm local{};
  localtime_r(&utc_seconds, &local);
  daylight = local.tm_isdst > 0;
  return prvsly::LocalMinutesEast(local, utc_seconds);
}

/// 2027-01-15 12:00 and 2027-07-15 12:00 UTC: winter and summer in the north.
constexpr std::time_t kJanuary2027 = 1800014400;
constexpr std::time_t kJuly2027 = 1815652800;  ///< As `kJanuary2027`.
/// 2027-03-28 00:59:59 and 01:00:00 UTC, either side of Europe's change to
/// summer time.
constexpr std::time_t kBeforeEuropeSummer = 1806195599;
constexpr std::time_t kEuropeSummer = 1806195600;  ///< As `kBeforeEuropeSummer`.

void TestDaylightSaving() {
  const char *name = "daylight saving";
  bool daylight = false;
  const std::string_view berlin = prvsly::kNamedZones.at(ZoneOf("Berlin")).rule;
  Check(OffsetUnder(berlin, kJanuary2027, daylight) == 60 && !daylight && OffsetUnder(berlin, kJuly2027, daylight) == 120 && daylight,
        name, "Berlin: an hour east in winter, two in summer");
  Check(OffsetUnder(berlin, kBeforeEuropeSummer, daylight) == 60 && OffsetUnder(berlin, kEuropeSummer, daylight) == 120, name,
        "and summer time starts at 01:00 UTC on the last Sunday of March");
  const std::string_view sydney = prvsly::kNamedZones.at(ZoneOf("Sydney")).rule;
  Check(OffsetUnder(sydney, kJanuary2027, daylight) == 660 && OffsetUnder(sydney, kJuly2027, daylight) == 600, name,
        "Sydney's summer is January");
  const std::string_view new_york = prvsly::kNamedZones.at(ZoneOf("New York")).rule;
  Check(OffsetUnder(new_york, kJanuary2027, daylight) == -300 && OffsetUnder(new_york, kJuly2027, daylight) == -240, name,
        "New York: five hours west, four in summer");
  Check(OffsetUnder(prvsly::kNamedZones.at(ZoneOf("Tehran")).rule, kJuly2027, daylight) == 210, name, "Tehran's half hour");
  bool standard = true;
  for (const prvsly::NamedZone &zone : prvsly::kNamedZones) {
    const int winter = OffsetUnder(zone.rule, kJanuary2027, daylight);
    const int at = daylight ? OffsetUnder(zone.rule, kJuly2027, daylight) : winter;
    standard = standard && !daylight && at == zone.standard_minutes;
  }
  Check(standard, name, "every rule gives its standard offset outside its daylight saving");
  unsetenv("TZ");  // NOLINT(concurrency-mt-unsafe): as above
  tzset();
}

void TestLocalMinutesEast() {
  const char *name = "local minutes east";
  std::tm local{};
  local.tm_year = 127;  // 2027
  local.tm_mon = 0;
  local.tm_mday = 15;
  local.tm_hour = 13;
  Check(prvsly::LocalMinutesEast(local, kJanuary2027) == 60, name, "13:00 local at 12:00 UTC is an hour east");
  local.tm_mday = 14;
  local.tm_hour = 18;
  local.tm_min = 30;
  Check(prvsly::LocalMinutesEast(local, kJanuary2027) == -(17 * 60 + 30), name, "across midnight, the day before");
  std::tm leap{};
  leap.tm_year = 124;  // 2024
  leap.tm_mon = 2;
  leap.tm_mday = 1;
  constexpr std::time_t kMarch2024 = 1709251200;  // 2024-03-01 00:00 UTC, after a 29th of February
  Check(prvsly::LocalMinutesEast(leap, kMarch2024) == 0, name, "a leap year's March counts its 29th of February");
}

}  // namespace

int main() {
  TestNames();
  TestLimits();
  TestNextZoneFile();
  TestNextZoneFileLimits();
  TestNextZoneName();
  TestReadTimeZone();
  TestTable();
  TestRules();
  TestDaylightSaving();
  TestLocalMinutesEast();
  return prvsly::test::Finish();
}
