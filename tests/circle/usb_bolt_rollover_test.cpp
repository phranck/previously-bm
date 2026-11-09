#include <usbkeyboardbolt.cpp>

#include <array>
#include <cstddef>
#include <initializer_list>

#include "core/testing/check.hpp"

namespace {

using prvsly::test::Check;

constexpr const char *kName = "Bolt keyboard rollover";
constexpr unsigned kLeftShift = 0x02;
constexpr unsigned kErrorRollover = 0x01;

using BitmapReport = std::array<unsigned char, 16>;
using BootReport = std::array<unsigned char, 8>;

BitmapReport Bitmap(unsigned modifiers, std::initializer_list<unsigned> bits) {
  BitmapReport report{};
  report.at(0) = static_cast<unsigned char>(modifiers);
  for (const unsigned bit : bits) {
    report.at(1 + (bit / 8)) |= static_cast<unsigned char>(1U << (bit % 8));
  }
  return report;
}

BootReport Decode(const BitmapReport &report) {
  BootReport output{};
  output.fill(0xFF);
  const int accepted = USBKeyboardBoltDecodeReport(report.data(), static_cast<unsigned>(report.size()), output.data());
  Check(accepted == 1, kName, "a 16-byte bitmap report is accepted");
  return output;
}

void TestKeyRangesAndModifiers() {
  Check(Decode(Bitmap(kLeftShift, {0})) == BootReport{kLeftShift, 0, 0x04, 0, 0, 0, 0, 0}, kName,
        "A and Left Shift keep their usages");
  Check(Decode(Bitmap(0, {111})).at(2) == 0x73, kName, "the first range ends at F24");
  Check(Decode(Bitmap(0, {112})).at(2) == 0x87 && Decode(Bitmap(0, {116})).at(2) == 0x8B, kName,
        "the international-key range is preserved");
  Check(Decode(Bitmap(0, {117})).at(2) == 0x90 && Decode(Bitmap(0, {119})).at(2) == 0x92, kName,
        "the LANG range is preserved");
}

void TestSixKeysAreOrdered() {
  Check(Decode(Bitmap(0, {117, 0, 40, 3, 112, 22})) == BootReport{0, 0, 0x04, 0x07, 0x1A, 0x2C, 0x87, 0x90},
        kName, "six keys are reported in usage order");
}

void TestSevenKeysAreRollover() {
  Check(Decode(Bitmap(kLeftShift, {0, 1, 2, 3, 4, 5, 6})) ==
            BootReport{kLeftShift, 0, kErrorRollover, kErrorRollover, kErrorRollover, kErrorRollover,
                       kErrorRollover, kErrorRollover},
        kName, "seven keys produce ErrorRollOver in every key slot");
}

void TestEverySetBitIsRollover() {
  Check(Decode(Bitmap(0, {0, 1, 2, 3, 4, 5, 119})) ==
            BootReport{0, 0, kErrorRollover, kErrorRollover, kErrorRollover, kErrorRollover, kErrorRollover,
                       kErrorRollover},
        kName, "a seventh key in the LANG range also produces ErrorRollOver");
}

void TestInvalidSizeLeavesOutputUntouched() {
  BitmapReport input{};
  BootReport output{};
  output.fill(0xFF);
  const int accepted = USBKeyboardBoltDecodeReport(input.data(), 8, output.data());
  Check(accepted == 0 && output.at(0) == 0xFF && output.at(7) == 0xFF, kName,
        "a report of another size is rejected without changing the output");
}

}  // namespace

int main() {
  TestKeyRangesAndModifiers();
  TestSixKeysAreOrdered();
  TestSevenKeysAreRollover();
  TestEverySetBitIsRollover();
  TestInvalidSizeLeavesOutputUntouched();
  return prvsly::test::Finish();
}
