//
// fat_stamp_test.cpp
//
// Tests FAT's modified time and FatFs's paths (core/storage/fat_stamp.hpp):
// FAT's words read as their time to the even second, its last day reads, a
// date of 0 reads as unknown, a path on a volume is cut rather
// than written past its buffer, and a volume's root is told from what is on
// it.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/storage/fat_stamp.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstdint>
#include <string_view>

namespace {

using prvsly::CardTime;
using prvsly::test::Check;

/// A buffer for every path these tests write.
constexpr std::size_t kPathBytes = 32;

/**
 * @brief Whether two times are the same in every field.
 * @param one A time.
 * @param other Another.
 * @return True if they are.
 */
bool Same(const CardTime &one, const CardTime &other) {
  return one.year == other.year && one.month == other.month && one.day == other.day && one.hour == other.hour &&
         one.minute == other.minute && one.second == other.second;
}

void TestReading() {
  const char *name = "reading";
  const prvsly::FatStamp stamp{.date = static_cast<std::uint16_t>((46U << 9U) | (10U << 5U) | 30U),
                               .time = static_cast<std::uint16_t>((5U << 11U) | (41U << 5U) | 29U)};
  Check(Same(prvsly::FromFatStamp(stamp), CardTime{.year = 2026, .month = 10, .day = 30, .hour = 5, .minute = 41, .second = 58}), name,
        "the words as FAT lays them out read as their time, the second doubled");
  const prvsly::FatStamp last{.date = static_cast<std::uint16_t>((127U << 9U) | (12U << 5U) | 31U),
                              .time = static_cast<std::uint16_t>((23U << 11U) | (59U << 5U) | 29U)};
  Check(Same(prvsly::FromFatStamp(last), CardTime{.year = 2107, .month = 12, .day = 31, .hour = 23, .minute = 59, .second = 58}), name,
        "FAT's last day reads");
  Check(prvsly::FromFatStamp({.date = 0, .time = 0x1234}).year == 0, name, "a date of 0 reads as unknown");
}

void TestVolumePath() {
  const char *name = "volume path";
  std::array<char, kPathBytes> out{};
  Check(prvsly::VolumePath("SD", "/disks/a.img", out) == 15 && std::string_view{out.data()} == "SD:/disks/a.img", name,
        "volume, ':' and the path, with a NUL");
  Check(prvsly::VolumePath("SD", "", out) == 3 && std::string_view{out.data()} == "SD:", name, "the root");
  const std::string_view fits = "/abcdefghijklmnopqrstuvwxyz0";  // 28 characters: 31 with "SD:", and the NUL
  Check(prvsly::VolumePath("SD", fits, out) == 31, name, "a name that just fits, with its NUL");
  Check(prvsly::VolumePath("SD", "/abcdefghijklmnopqrstuvwxyz01", out) == 0, name, "one character more doesn't");
}

void TestVolumeRoot() {
  const char *name = "volume root";
  Check(prvsly::IsVolumeRoot("SD:/") && prvsly::IsVolumeRoot("SD:") && prvsly::IsVolumeRoot("/") &&
            prvsly::IsVolumeRoot("") && prvsly::IsVolumeRoot("//"),
        name, "the root, with and without its volume");
  Check(prvsly::IsVolumeRoot(".") && prvsly::IsVolumeRoot("./") && prvsly::IsVolumeRoot("SD:/.") &&
            prvsly::IsVolumeRoot("/./"),
        name, "the folder itself");
  Check(!prvsly::IsVolumeRoot("SD:/disks") && !prvsly::IsVolumeRoot("/roms/") && !prvsly::IsVolumeRoot("..") &&
            !prvsly::IsVolumeRoot("./a") && !prvsly::IsVolumeRoot("SD:a"),
        name, "a folder or a file on it is not");
}

}  // namespace

int main() {
  TestReading();
  TestVolumePath();
  TestVolumeRoot();
  return prvsly::test::Finish();
}
