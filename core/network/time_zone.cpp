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
#include "core/text/text_line.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <string_view>

namespace prvsly {

namespace {

/// `10`: minutes after the hour below it take a leading zero, so they
/// always have two digits.
constexpr unsigned kDecimalBase = 10;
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
  if (hours < kDecimalBase) {
    name << '0';
  }
  name << hours;
  if (minutes < kDecimalBase) {
    name << '0';
  }
  return name << minutes;
}

/**
 * @brief Copies a name and its NUL.
 * @param name The name.
 * @param out Where it goes, any size.
 * @return The name's length; `0` if it doesn't fit with its NUL.
 */
std::size_t CopyName(const TextLine &name, std::span<char> out) {
  const std::string_view text = name.View();
  if (text.size() >= out.size()) {
    return 0;
  }
  std::copy(text.begin(), text.end(), out.begin());
  At(out, text.size()) = '\0';
  return text.size();
}

}  // namespace

bool TimeZoneValid(int minutes_east) { return std::abs(minutes_east) < kTimeZoneMinutesLimit; }

std::size_t PosixTimeZone(int minutes_east, std::span<char> out) {
  if (!TimeZoneValid(minutes_east)) {
    return 0;
  }
  const unsigned offset = static_cast<unsigned>(std::abs(minutes_east));
  const unsigned minutes = offset % kMinutesPerHour;
  TextLine name;
  // POSIX counts west of UTC as positive.
  name << kUtc << (minutes_east > 0 ? '-' : '+') << offset / kMinutesPerHour << ':';
  if (minutes < kDecimalBase) {
    name << '0';
  }
  name << minutes;
  return CopyName(name, out);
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
  return CopyName(name, out);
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
