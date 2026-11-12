//
// pixel_lines_test.cpp
//
// Tests the conversion of a line of pixels (core/picture/pixel_lines.hpp):
// the fastest way, NEON on a 64-bit Arm such as the Mac, gives the same
// pixels as a pixel at a time, for random pixels and for the edge values of
// each channel, on lines whose width is and is not a multiple of a vector's
// pixels; and a pixel at a time gives what `Rgb565FromRgb()` and
// `Rgb565ToArgb()` give.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/picture/pixel_lines.hpp"
#include "core/picture/rgb565.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <random>
#include <span>
#include <vector>

namespace {

using prvsly::test::Check;

/// The name the checks are reported under.
constexpr const char *kName = "pixel lines";
/// The widths the lines are tested at: none, one pixel, one less and one
/// more than a vector of 8 and of 16, two vectors and a bit, and the NeXT's
/// `1120`, which is 70 vectors of 16.
constexpr std::array<std::size_t, 9> kWidths{0, 1, 7, 9, 15, 17, 33, 47, 1120};
/// The seed of the random pixels, fixed so a failure repeats: `209`.
constexpr std::uint32_t kSeed = 209;
/// The values a byte has: `256`.
constexpr std::size_t kByteValues = 256;
/// The values an RGB565 pixel has: `65536`.
constexpr std::size_t kRgb565Values = 65536;
/// A channel's values where its kept bits change, beside its smallest and
/// largest: each is checked as blue, green and red.
constexpr std::array<std::uint8_t, 8> kEdgeBytes{0x00, 0x03, 0x04, 0x07, 0x08, 0x7F, 0x80, 0xFF};
/// Where green lies in a 32-bit pixel's bytes: byte `1`, after blue's `0`.
constexpr std::size_t kGreenByte = 1;
/// Where red lies: byte `2`.
constexpr std::size_t kRedByte = 2;
/// A channel's largest byte, and an opaque alpha: `0xFF`.
constexpr std::uint8_t kFullByte = 0xFF;
/// An empty alpha: `0x00`.
constexpr std::uint8_t kNoAlpha = 0x00;
/// White in RGB565: `0xFFFF`.
constexpr std::uint16_t kWhite565 = 0xFFFF;

/**
 * @brief Converts a line of 32-bit pixels both ways and compares them, and
 *        each pixel with `Rgb565FromRgb()`.
 * @param bytes The pixels' bytes, blue, green, red and alpha.
 * @param width The pixels to convert, at most a quarter of @p bytes.
 * @return `true` if every pixel is the same all three ways.
 */
bool SameBgra(const std::vector<std::uint8_t> &bytes, std::size_t width) {
  std::vector<std::uint16_t> fast(width);
  std::vector<std::uint16_t> portable(width);
  av::BgraToRgb565(bytes, fast);
  av::BgraToRgb565Portable(bytes, portable);
  bool same = fast == portable;
  for (std::size_t pixel = 0; pixel < width; ++pixel) {
    const std::size_t start = pixel * av::kBgraBytesPerPixel;
    same = same && portable.at(pixel) == av::Rgb565FromRgb(bytes.at(start + kRedByte), bytes.at(start + kGreenByte), bytes.at(start));
  }
  return same;
}

/**
 * @brief Converts a line of RGB565 pixels both ways and compares them, and
 *        each pixel with `Rgb565ToArgb()`.
 * @param pixels The pixels.
 * @param width The pixels to convert, at most as many as @p pixels has.
 * @return `true` if every pixel is the same all three ways.
 */
bool SameRgb565(const std::vector<std::uint16_t> &pixels, std::size_t width) {
  std::vector<std::uint32_t> fast(width);
  std::vector<std::uint32_t> portable(width);
  av::Rgb565ToArgbLine(pixels, fast);
  av::Rgb565ToArgbLinePortable(pixels, portable);
  bool same = fast == portable;
  for (std::size_t pixel = 0; pixel < width; ++pixel) {
    same = same && portable.at(pixel) == av::Rgb565ToArgb(pixels.at(pixel));
  }
  return same;
}

void TestBgraRandom() {
  std::mt19937 random{kSeed};
  std::uniform_int_distribution<unsigned> byte{0, kByteValues - 1};
  bool same = true;
  for (const std::size_t width : kWidths) {
    std::vector<std::uint8_t> bytes(width * av::kBgraBytesPerPixel);
    for (std::uint8_t &value : bytes) {
      value = static_cast<std::uint8_t>(byte(random));
    }
    same = same && SameBgra(bytes, width);
  }
  Check(same, kName, "random 32-bit pixels convert to the same RGB565 both ways, at every width");
}

void TestBgraEdges() {
  std::vector<std::uint8_t> bytes;
  for (const std::uint8_t red : kEdgeBytes) {
    for (const std::uint8_t green : kEdgeBytes) {
      for (const std::uint8_t blue : kEdgeBytes) {
        bytes.insert(bytes.end(), {blue, green, red, kFullByte});
      }
    }
  }
  const std::size_t pixels = bytes.size() / av::kBgraBytesPerPixel;
  bool same = true;
  for (const std::size_t width : kWidths) {
    same = same && (width > pixels || SameBgra(bytes, width));
  }
  Check(same && SameBgra(bytes, pixels), kName, "and every mix of each channel's edge values");
  const std::vector<std::uint8_t> white{kFullByte, kFullByte, kFullByte, kNoAlpha};
  std::vector<std::uint16_t> out(1);
  av::BgraToRgb565(white, out);
  Check(out.front() == kWhite565, kName, "white with alpha 0 is white: the alpha byte is not read");
}

void TestRgb565Every() {
  std::vector<std::uint16_t> pixels(kRgb565Values);
  for (std::size_t value = 0; value < kRgb565Values; ++value) {
    pixels.at(value) = static_cast<std::uint16_t>(value);
  }
  bool same = SameRgb565(pixels, kRgb565Values);
  for (const std::size_t width : kWidths) {
    same = same && SameRgb565(pixels, width);
  }
  Check(same, kName, "every RGB565 pixel converts to the same 0xAARRGGBB both ways, at every width");
}

void TestRgb565Random() {
  std::mt19937 random{kSeed};
  std::uniform_int_distribution<unsigned> value{0, kRgb565Values - 1};
  bool same = true;
  for (const std::size_t width : kWidths) {
    std::vector<std::uint16_t> pixels(width);
    for (std::uint16_t &pixel : pixels) {
      pixel = static_cast<std::uint16_t>(value(random));
    }
    same = same && SameRgb565(pixels, width);
  }
  Check(same, kName, "and random lines of them");
}

}  // namespace

int main() {
  TestBgraRandom();
  TestBgraEdges();
  TestRgb565Every();
  TestRgb565Random();
  return prvsly::test::Finish();
}
