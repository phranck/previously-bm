//
// time_zone_test.cpp
//
// Tests the time zone as POSIX's TZ names it (core/network/time_zone.hpp):
// east of UTC with a minus, west with a plus, minutes in two digits, the
// zones Circle can't set refused, and a name that doesn't fit cut off
// rather than written past its buffer. And the zone file of NeXTSTEP's: the
// very bytes of its own GMT-8, the offset and the abbreviation of other
// zones, and the files refused. And the names of NeXTSTEP's own zone files.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/network/time_zone.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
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
  Check(Name(14 * 60, out) == "UTC-14:00" && Name(-12 * 60, out) == "UTC+12:00", name, "the menu's ends, UTC+14 and UTC-12");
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
        "the menu's ends, UTC+14 and UTC-12");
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
  Check(ZoneName(-12 * 60, out) == "GMT-12" && ZoneName(14 * 60, out) == "GMT+14", name, "two digits at the menu's ends");
  Check(ZoneName(5 * 60 + 30, out).empty() && ZoneName(-(3 * 60 + 45), out).empty(), name, "a zone with minutes past the hour has no name");
  Check(ZoneName(24 * 60, out).empty(), name, "nor has a zone that isn't valid");
  std::array<char, prvsly::kNextZoneNameBytesMax> longest{};
  Check(prvsly::NextZoneName(-23 * 60, longest) == 6 && prvsly::NextZoneName(-23 * 60, std::span<char>{longest}.first(6)) == 0, name,
        "the longest name fits kNextZoneNameBytesMax, and a name that doesn't fit with its NUL gives 0");
}

}  // namespace

int main() {
  TestNames();
  TestLimits();
  TestNextZoneFile();
  TestNextZoneFileLimits();
  TestNextZoneName();
  return prvsly::test::Finish();
}
