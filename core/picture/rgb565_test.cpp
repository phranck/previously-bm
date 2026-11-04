//
// rgb565_test.cpp
//
// Tests of `core/picture/rgb565.hpp`: the emulator's RGB565 pixels widened to
// the screens' `0xAARRGGBB`, and eight-bit channels narrowed to an RGB565
// pixel, against values worked out by hand.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/picture/rgb565.hpp"
#include "core/testing/check.hpp"

#include <cstdint>

namespace {

using prvsly::test::Check;

constexpr const char *kName = "rgb565";

void TestRgb565ToArgb() {
  Check(av::Rgb565ToArgb(0x0000) == 0xFF000000U, kName, "black is opaque black");
  Check(av::Rgb565ToArgb(0xFFFF) == 0xFFFFFFFFU, kName, "white stays white");
  Check(av::Rgb565ToArgb(0xF800) == 0xFFFF0000U, kName, "red's five bits fill its byte");
  Check(av::Rgb565ToArgb(0x07E0) == 0xFF00FF00U, kName, "green's six bits fill its byte");
  Check(av::Rgb565ToArgb(0x001F) == 0xFF0000FFU, kName, "blue's five bits fill its byte");
  // One step of red (bits 15:11 = 1) is 0b00001000 widened with its top bits:
  // 0x08; green's 0b000001 is 0x04; blue's 0b00001 is 0x08.
  Check(av::Rgb565ToArgb(0x0821) == 0xFF080408U, kName, "the darkest step of each channel");
  // 0x5555: red 0x0A, green 0x2A, blue 0x15, each widened on its own.
  Check(av::Rgb565ToArgb(0x5555) == 0xFF52AAADU, kName, "a mixed colour, channel by channel");
}

void TestRgb565FromRgb() {
  Check(av::Rgb565FromRgb(0x00, 0x00, 0x00) == 0x0000, kName, "black narrows to 0");
  Check(av::Rgb565FromRgb(0xFF, 0xFF, 0xFF) == 0xFFFF, kName, "white narrows to every bit set");
  Check(av::Rgb565FromRgb(0xFF, 0x00, 0x00) == 0xF800, kName, "red keeps its top five bits in 15:11");
  Check(av::Rgb565FromRgb(0x00, 0xFF, 0x00) == 0x07E0, kName, "green keeps its top six bits in 10:5");
  Check(av::Rgb565FromRgb(0x00, 0x00, 0xFF) == 0x001F, kName, "blue keeps its top five bits in 4:0");
  // The NeXT's grays: 0x55 is red and blue 0b01010, green 0b010101; 0xAA is
  // 0b10101 and 0b101010.
  Check(av::Rgb565FromRgb(0x55, 0x55, 0x55) == 0x52AA, kName, "the dark gray");
  Check(av::Rgb565FromRgb(0xAA, 0xAA, 0xAA) == 0xAD55, kName, "the light gray");
  // A pixel widened and narrowed again is the pixel it was.
  constexpr std::uint16_t kMixed = 0x5555;
  const std::uint32_t widened = av::Rgb565ToArgb(kMixed);
  Check(av::Rgb565FromRgb(static_cast<std::uint8_t>(widened >> av::rgb565::kArgbRedShift),
                          static_cast<std::uint8_t>(widened >> av::rgb565::kArgbGreenShift),
                          static_cast<std::uint8_t>(widened)) == kMixed,
        kName, "widened and narrowed again, a pixel is unchanged");
}

}  // namespace

int main() {
  TestRgb565ToArgb();
  TestRgb565FromRgb();
  return prvsly::test::Finish();
}
