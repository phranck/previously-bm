//
// screenshot_test.cpp
//
// Tests the screen as a PPM (core/screenshot/screenshot.h): an area inside
// the frame buffer converts, its channels scaled to 255, and an area that
// reaches past the buffer's last row or column, or starts before its first,
// converts to nothing and reads nothing past the buffer. A picture in place
// of the emulator's is what a display shows, whole, and one without pixels or
// a size leaves the frame buffer's area.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/screenshot/screenshot.h"
#include "core/testing/check.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

namespace {

using prvsly::test::Check;

constexpr const char *kName = "screenshot";
constexpr int kPitch = 4;                 ///< The test buffer's pixels a row.
constexpr int kRows = 3;                  ///< Its rows.
constexpr std::uint16_t kWhite = 0xFFFF;  ///< RGB565 white.
constexpr std::uint16_t kRed = 0xF800;    ///< RGB565 red.
constexpr std::uint16_t kGreen = 0x07E0;  ///< RGB565 green.
constexpr std::uint16_t kBlue = 0x001F;   ///< RGB565 blue.
constexpr std::size_t kOutBytes = 64;     ///< Room for every image below.

/// A frame buffer of `kPitch` by `kRows`, white in its last row and black
/// elsewhere, held to exactly its size, so the sanitizer sees a read past it.
constexpr std::array<std::uint16_t, kPitch * kRows> kPixels{0, 0, 0, 0, 0, 0, 0, 0, kWhite, kWhite, kWhite, kWhite};
/// A picture one row tall and as wide as the frame buffer, a color a column.
constexpr std::array<std::uint16_t, kPitch> kStripe{kRed, kGreen, kBlue, kWhite};
/// The stripe as a picture in place of the emulator's.
constexpr prvsly_replacement kStripePicture{.pixels = kStripe.data(), .width = kPitch, .height = 1};

/** @brief A PPM pixel's red, green and blue. */
using Rgb = std::array<unsigned char, PRVSLY_PPM_BYTES_PER_PIXEL>;

/// Red in a PPM.
constexpr Rgb kRedRgb{PRVSLY_PPM_CHANNEL_MAX, 0, 0};
/// Green in a PPM.
constexpr Rgb kGreenRgb{0, PRVSLY_PPM_CHANNEL_MAX, 0};
/// Blue in a PPM.
constexpr Rgb kBlueRgb{0, 0, PRVSLY_PPM_CHANNEL_MAX};
/// White in a PPM.
constexpr Rgb kWhiteRgb{PRVSLY_PPM_CHANNEL_MAX, PRVSLY_PPM_CHANNEL_MAX, PRVSLY_PPM_CHANNEL_MAX};

/**
 * @brief An area of the test buffer, with no picture over it.
 * @param left Its left column.
 * @param top Its top row.
 * @param width Its columns.
 * @param height Its rows.
 * @return The screen.
 */
prvsly_screen Area(int left, int top, int width, int height) {
  return {.pixels = kPixels.data(), .pitch = kPitch, .rows = kRows, .left = left, .top = top, .width = width, .height = height};
}

/**
 * @brief One pixel of a PPM the test made.
 * @param out The PPM.
 * @param header Its header's bytes.
 * @param index The pixel, counted row by row from the top left.
 * @return Its red, green and blue.
 */
Rgb PixelAt(const std::array<unsigned char, kOutBytes> &out, std::size_t header, std::size_t index) {
  Rgb rgb{};
  std::copy_n(out.begin() + static_cast<std::ptrdiff_t>(header + (index * PRVSLY_PPM_BYTES_PER_PIXEL)), rgb.size(), rgb.begin());
  return rgb;
}

void TestInside() {
  std::array<unsigned char, kOutBytes> out{};
  // Two pixels of the last row.
  const prvsly_screen screen = Area(1, kRows - 1, 2, 1);
  const unsigned length = prvsly_screenshot_ppm(&screen, out.data(), out.size());
  const std::string_view header = "P6\n2 1\n255\n";
  const std::size_t pixels_bytes = 2 * PRVSLY_PPM_BYTES_PER_PIXEL;
  Check(length == header.size() + pixels_bytes && std::equal(header.begin(), header.end(), out.begin()), kName,
        "an area inside the buffer converts, after its header");
  Check(out.at(header.size()) == PRVSLY_PPM_CHANNEL_MAX && out.at(header.size() + pixels_bytes - 1) == PRVSLY_PPM_CHANNEL_MAX,
        kName, "white's channels at 255");
}

void TestOutside() {
  std::array<unsigned char, kOutBytes> out{};
  const prvsly_screen below = Area(0, 1, 2, kRows);
  Check(prvsly_screenshot_ppm(&below, out.data(), out.size()) == 0, kName, "an area reaching past the last row converts to nothing");
  const prvsly_screen right = Area(kPitch - 1, 0, 2, 1);
  Check(prvsly_screenshot_ppm(&right, out.data(), out.size()) == 0, kName, "nor one reaching past the last column");
  const prvsly_screen above = Area(0, -1, 1, 1);
  Check(prvsly_screenshot_ppm(&above, out.data(), out.size()) == 0, kName, "nor one starting before the first row");
}

void TestReplacement() {
  constexpr std::size_t kHeader = std::string_view{"P6\n4 1\n255\n"}.size();
  std::array<unsigned char, kOutBytes> out{};
  const prvsly_screen frame = Area(1, 0, 2, kRows);
  const prvsly_screen shown = prvsly_screen_shown(&frame, &kStripePicture);
  Check(prvsly_screenshot_ppm(&shown, out.data(), out.size()) == kHeader + (kPitch * PRVSLY_PPM_BYTES_PER_PIXEL), kName,
        "a picture in place of the emulator's is shown whole, at its own size");
  Check(PixelAt(out, kHeader, 0) == kRedRgb && PixelAt(out, kHeader, 1) == kGreenRgb && PixelAt(out, kHeader, 2) == kBlueRgb &&
            PixelAt(out, kHeader, 3) == kWhiteRgb,
        kName, "its pixels, and none of the frame buffer's");

  prvsly_replacement none = kStripePicture;
  none.width = 0;
  const prvsly_screen without_width = prvsly_screen_shown(&frame, &none);
  none = {.pixels = nullptr, .width = kPitch, .height = 1};
  const prvsly_screen without_pixels = prvsly_screen_shown(&frame, &none);
  Check(without_width.pixels == frame.pixels && without_width.left == frame.left && without_width.width == frame.width &&
            without_pixels.pixels == frame.pixels && without_pixels.height == frame.height,
        kName, "one without a width or without pixels leaves the frame buffer's area");
}

}  // namespace

int main() {
  TestInside();
  TestOutside();
  TestReplacement();
  return prvsly::test::Finish();
}
