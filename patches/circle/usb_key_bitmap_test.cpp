//
// usb_key_bitmap_test.cpp
//
// Tests of the Logitech Bolt receiver's keyboard reports read as boot
// reports (include/circle/usb/usbkeybitmap.h, which
// patches/circle/usb_key_bitmap.diff adds to Circle): the modifier byte is
// kept and the reserved byte is 0; each run of bits stands for its usages,
// A to F24, the international keys and LANG1 to LANG3; six keys down are
// all reported, in the order of their usages, and seven or more are
// ErrorRollOver in all six places; and a report of another size is no
// bitmap report.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/usb/usbkeybitmap.h>

#include <array>
#include <cstdint>
#include <initializer_list>

#include "core/testing/check.hpp"

namespace {

using prvsly::test::Check;

constexpr const char *kName = "Bolt keyboard reports";

constexpr unsigned kBootReportSize = 2 + KEYBITMAP_BOOT_KEYS;  ///< A boot report's bytes.
constexpr unsigned kBitsPerByte = 8;                           ///< A byte's bits.
constexpr u8 kLeftShift = 0x02;                                ///< Left Shift in the modifier byte.

using BitmapReport = std::array<u8, KEYBITMAP_REPORT_SIZE>;  ///< A bitmap report.
using BootReport = std::array<u8, kBootReportSize>;          ///< A boot report.

/// @brief A bitmap report.
/// @param modifiers Its modifier byte.
/// @param bits The bits set, 0 the lowest bit of the second byte.
/// @return The report.
BitmapReport Bitmap(u8 modifiers, std::initializer_list<unsigned> bits) {
  BitmapReport report{};
  report.at(0) = modifiers;
  for (const unsigned bit : bits) {
    report.at(1 + (bit / kBitsPerByte)) |= static_cast<u8>(1U << (bit % kBitsPerByte));
  }
  return report;
}

/// @brief A bitmap report read as a boot report.
/// @param report The report.
/// @return The boot report; 0xFF in every byte if it was refused.
BootReport Read(const BitmapReport &report) {
  BootReport boot{};
  boot.fill(0xFF);
  (void)KeyBitmapToBootReport(report.data(), static_cast<unsigned>(report.size()), boot.data());
  return boot;
}

void TestKeys() {
  Check(Read(Bitmap(kLeftShift, {0})) == BootReport{kLeftShift, 0, 0x04, 0, 0, 0, 0, 0}, kName,
        "the first bit is A, with the modifier byte kept and the reserved byte 0");
  Check(Read(Bitmap(0, {111}))[2] == 0x73, kName, "the first run's last bit is F24");
  Check(Read(Bitmap(0, {112}))[2] == 0x87 && Read(Bitmap(0, {116}))[2] == 0x8B, kName,
        "the next five are International1 to International5");
  Check(Read(Bitmap(0, {117}))[2] == 0x90 && Read(Bitmap(0, {119}))[2] == 0x92, kName,
        "and the last three LANG1 to LANG3");
  Check(Read(Bitmap(0, {})) == BootReport{}, kName, "no key down is an empty report");
}

void TestManyKeys() {
  Check(Read(Bitmap(0, {117, 0, 40, 3, 112, 22})) == BootReport{0, 0, 0x04, 0x07, 0x1A, 0x2C, 0x87, 0x90}, kName,
        "six keys down are all reported, in the order of their usages");
  const BootReport rollover = Read(Bitmap(kLeftShift, {0, 1, 2, 3, 4, 5, 6}));
  Check(rollover == BootReport{kLeftShift, 0, KEYBITMAP_ERROR_ROLL_OVER, KEYBITMAP_ERROR_ROLL_OVER,
                               KEYBITMAP_ERROR_ROLL_OVER, KEYBITMAP_ERROR_ROLL_OVER, KEYBITMAP_ERROR_ROLL_OVER,
                               KEYBITMAP_ERROR_ROLL_OVER},
        kName, "seven are ErrorRollOver in all six places, with the modifiers kept");
}

void TestOtherReports() {
  const std::array<u8, kBootReportSize> boot_sized{0, 0, 0x04, 0, 0, 0, 0, 0};
  BootReport out{};
  out.fill(0xFF);
  Check(!KeyBitmapToBootReport(boot_sized.data(), static_cast<unsigned>(boot_sized.size()), out.data()) &&
            out[0] == 0xFF && out[kBootReportSize - 1] == 0xFF,
        kName, "a report of another size is no bitmap report, and nothing is written");
}

}  // namespace

int main() {
  TestKeys();
  TestManyKeys();
  TestOtherReports();
  return prvsly::test::Finish();
}
