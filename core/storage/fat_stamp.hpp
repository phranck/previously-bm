/**
 * @file fat_stamp.hpp
 * @brief A file's modified time as FAT stores it, and a path on a FatFs
 *        volume.
 *
 * FAT keeps a file's time in two 16-bit words, a date and a time of day,
 * from 1980 to 2107 and to the even second. FatFs names a file on a volume
 * as `volume:/path`. Pure computation, so `core/storage/fat_stamp_test.cpp`
 * tests both on the host; `boards/raspberry-pi/storage/card.hpp` uses them
 * on the Pi.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_STORAGE_FAT_STAMP_HPP_
#define PRVSLY_CORE_STORAGE_FAT_STAMP_HPP_

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace prvsly {

/**
 * @brief A file's modified time, in local time; year `0` means unknown.
 *
 * The card's entries carry one (`card::Entry::modified` in
 * `boards/raspberry-pi/storage/card.hpp`), read from FAT's words by
 * `FromFatStamp()`.
 */
struct CardTime {
  /// The year, `1980` to `2107`, or `0`, the default, for unknown.
  std::uint16_t year = 0;
  std::uint8_t month = 0;   ///< The month, `1` to `12`; `0` by default.
  std::uint8_t day = 0;     ///< The day, `1` to `31`; `0` by default.
  std::uint8_t hour = 0;    ///< The hour, `0` to `23`; `0` by default.
  std::uint8_t minute = 0;  ///< The minute, `0` to `59`; `0` by default.
  /// The second, `0` to `59`; `0` by default. FAT keeps it to the even
  /// second.
  std::uint8_t second = 0;
};

/** @brief FAT's two words for a file's modified time. */
struct FatStamp {
  /// Bits `15` to `9` the year from 1980, `8` to `5` the month, `4` to `0`
  /// the day; `0`, the default, for none.
  std::uint16_t date = 0;
  /// Bits `15` to `11` the hour, `10` to `5` the minute, `4` to `0` half the
  /// second; `0` by default.
  std::uint16_t time = 0;
};

/// The first year FAT can store: `1980`, a date word's year `0`, which
/// `FromFatStamp()` adds to the year the word holds, so the last is `2107`.
inline constexpr std::uint16_t kFatFirstYear = 1980;

/**
 * @brief The time FAT's words stand for.
 * @param stamp Any words.
 * @return The time, each field as the words hold it, so a month of `13` to
 *         `15` stays; year `0` if the date is `0`, which FAT uses for none.
 */
[[nodiscard]] CardTime FromFatStamp(FatStamp stamp);

/**
 * @brief A path on a volume, as FatFs names it: `"SD:/disks/a.img"`.
 *
 * The card's calls put the card's volume, `"SD"`, in front of every path
 * this way (`card::VolumePath` in `boards/raspberry-pi/storage/card.cpp`),
 * into room for `640` bytes (`card::kPathBytes`).
 *
 * @param volume The volume's name, without its `':'`.
 * @param path The path on the volume, from its root: `"/disks/a.img"`;
 *        empty for the root.
 * @param out Where the name and its NUL go, any size.
 * @return The name's length without the NUL, or `0` if it doesn't fit, and
 *         then the card's calls answer `card::Result::Invalid`.
 */
std::size_t VolumePath(std::string_view volume, std::string_view path, std::span<char> out);

/**
 * @brief Whether a path names a volume's root, which FatFs can't `stat()`.
 *
 * The Pi's `stat()` answers for the root itself, as a folder anyone may
 * read, write and enter (`__wrap_stat` in
 * `boards/raspberry-pi/posix/posix.cpp`).
 *
 * @param path The path, with or without its volume: `"SD:/"`, `"/"`, `""`,
 *        `"."` or `"./"`, with any number of `'/'` before the rest.
 * @return `true` if it names the root, `false` otherwise.
 */
[[nodiscard]] bool IsVolumeRoot(std::string_view path);

}  // namespace prvsly

#endif  // PRVSLY_CORE_STORAGE_FAT_STAMP_HPP_
