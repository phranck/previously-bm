/**
 * @file fat_stamp.cpp
 * @brief FAT's modified time and FatFs's paths: see `fat_stamp.hpp`.
 *
 * Each place and width below is FAT's, so another value reads or writes
 * another field.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/storage/fat_stamp.hpp"

#include "core/memory/span_at.hpp"

#include <algorithm>

namespace prvsly {

namespace {

constexpr unsigned kYearShift = 9;         ///< The year's place in FAT's date word: bit `9`.
constexpr unsigned kYearMask = 0x7FU;      ///< Its seven bits, `0x7F`: 1980 to 2107.
constexpr unsigned kMonthShift = 5;        ///< The month's place in the date word: bit `5`.
constexpr unsigned kMonthMask = 0x0FU;     ///< Its four bits, `0x0F`.
/// The day's five bits, `0x1F`, at the date word's bottom.
constexpr unsigned kDayMask = 0x1FU;
constexpr unsigned kHourShift = 11;        ///< The hour's place in FAT's time word: bit `11`.
constexpr unsigned kHourMask = 0x1FU;      ///< Its five bits, `0x1F`.
constexpr unsigned kMinuteShift = 5;       ///< The minute's place in the time word: bit `5`.
constexpr unsigned kMinuteMask = 0x3FU;    ///< Its six bits, `0x3F`.
/// The second's five bits, `0x1F`, at the time word's bottom.
constexpr unsigned kHalfSecondMask = 0x1FU;
/// FAT keeps the second in units of `2` seconds, so a stamp holds only even
/// seconds.
constexpr unsigned kSecondsPerUnit = 2;
/// What separates a volume's name from the path on it: `":"`.
constexpr std::string_view kVolumeSeparator = ":";
/// What separates a path's folders: `'/'`.
constexpr char kFolderSeparator = '/';
/// The name a folder has for itself: `"."`.
constexpr std::string_view kThisFolder = ".";
/// The same, as a folder's path: `"./"`.
constexpr std::string_view kThisFolderWithSeparator = "./";

}  // namespace

CardTime FromFatStamp(FatStamp stamp) {
  if (stamp.date == 0) {
    return {};
  }
  const unsigned date = stamp.date;
  const unsigned clock = stamp.time;
  return {.year = static_cast<std::uint16_t>(((date >> kYearShift) & kYearMask) + kFatFirstYear),
          .month = static_cast<std::uint8_t>((date >> kMonthShift) & kMonthMask),
          .day = static_cast<std::uint8_t>(date & kDayMask),
          .hour = static_cast<std::uint8_t>((clock >> kHourShift) & kHourMask),
          .minute = static_cast<std::uint8_t>((clock >> kMinuteShift) & kMinuteMask),
          .second = static_cast<std::uint8_t>((clock & kHalfSecondMask) * kSecondsPerUnit)};
}

std::size_t VolumePath(std::string_view volume, std::string_view path, std::span<char> out) {
  const std::size_t length = volume.size() + kVolumeSeparator.size() + path.size();
  if (length >= out.size()) {
    return 0;
  }
  auto end = std::copy(volume.begin(), volume.end(), out.begin());
  end = std::copy(kVolumeSeparator.begin(), kVolumeSeparator.end(), end);
  std::copy(path.begin(), path.end(), end);
  At(out, length) = '\0';
  return length;
}

bool IsVolumeRoot(std::string_view path) {
  const std::size_t separator = path.find(kVolumeSeparator);
  if (separator != std::string_view::npos) {
    path.remove_prefix(separator + kVolumeSeparator.size());
  }
  const std::size_t first = path.find_first_not_of(kFolderSeparator);
  path.remove_prefix(first == std::string_view::npos ? path.size() : first);
  return path.empty() || path == kThisFolder || path == kThisFolderWithSeparator;
}

}  // namespace prvsly
