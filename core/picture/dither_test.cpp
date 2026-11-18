//
// dither_test.cpp
//
// Tests ordered dithering into RGB565 (core/picture/dither.hpp): a color on
// a level draws that level everywhere, any 8 by 8 block of a color between
// two levels averages to the color within a 64th of a level, every pixel is
// one of the two levels around it, and the boot screen's dark gray mixes
// levels where rounding would draw one.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/picture/dither.hpp"
#include "core/picture/rgb565.hpp"
#include "core/testing/check.hpp"

#include <cmath>
#include <cstdint>

namespace {

using av::Dithered565;
using av::FineColor;
using prvsly::test::Check;

/// The side of the block whose places the matrix covers once: `8`.
constexpr int kBlock = 8;
/// The places in it: `64`.
constexpr double kPlaces = static_cast<double>(kBlock) * kBlock;
/// A byte's largest value: `255`.
constexpr double kByteMax = 255.0;
/// A fine channel's units per whole byte value: `256`.
constexpr double kFineUnit = 256.0;

/**
 * @brief One channel of an RGB565 pixel.
 * @param pixel The pixel.
 * @param shift The channel's lowest bit.
 * @param largest Its largest level.
 * @return Its level.
 */
std::uint32_t LevelIn(std::uint16_t pixel, unsigned shift, std::uint32_t largest) {
  return (std::uint32_t{pixel} >> shift) & largest;
}

/**
 * @brief The levels of one channel averaged over a block of places.
 * @param color The color drawn.
 * @param left The block's first column.
 * @param top Its first row.
 * @param shift The channel's lowest bit.
 * @param largest Its largest level.
 * @return The mean level.
 */
double MeanLevel(FineColor color, int left, int top, unsigned shift, std::uint32_t largest) {
  double sum = 0.0;
  for (int row = top; row < top + kBlock; ++row) {
    for (int column = left; column < left + kBlock; ++column) {
      sum += static_cast<double>(LevelIn(Dithered565(color, {.column = column, .row = row}), shift, largest));
    }
  }
  return sum / kPlaces;
}

/**
 * @brief The level a channel lies at, as a real number.
 * @param fine The channel.
 * @param largest Its largest level.
 * @return Its value times @p largest over `255`.
 */
double ExactLevel(std::uint16_t fine, std::uint32_t largest) {
  return static_cast<double>(fine) / kFineUnit * static_cast<double>(largest) / kByteMax;
}

void TestOnALevel() {
  const char *name = "dither";
  bool black = true;
  bool white = true;
  for (int row = 0; row < kBlock; ++row) {
    for (int column = 0; column < kBlock; ++column) {
      black = black && Dithered565({}, {.column = column, .row = row}) == 0;
      white = white && Dithered565({.red = 0xFF00, .green = 0xFF00, .blue = 0xFF00}, {.column = column, .row = row}) == 0xFFFF;
    }
  }
  Check(black, name, "black draws black at every place");
  Check(white, name, "white draws white at every place");
  Check(Dithered565({.red = 0xFFFF, .green = 0xFFFF, .blue = 0xFFFF}, {.column = 3, .row = 5}) == 0xFFFF, name, "values past full count as full");
}

void TestMeans() {
  const char *name = "dither";
  using namespace av::rgb565;
  bool near = true;
  bool between = true;
  for (std::uint32_t value = 0; value <= av::kFineFull; value += 0x0123U) {
    const auto fine = static_cast<std::uint16_t>(value);
    const FineColor color{.red = fine, .green = fine, .blue = fine};
    const double red = ExactLevel(fine, kRedMax);
    const double green = ExactLevel(fine, kGreenMax);
    near = near && std::fabs(MeanLevel(color, kBlock, 2 * kBlock, kRedShift, kRedMax) - red) <= 1.0 / kPlaces + 1e-9 &&
           std::fabs(MeanLevel(color, 0, 0, kGreenShift, kGreenMax) - green) <= 1.0 / kPlaces + 1e-9;
    for (int place = 0; place < kBlock * kBlock; ++place) {
      const std::uint32_t level = LevelIn(Dithered565(color, {.column = place % kBlock, .row = place / kBlock}), kRedShift, kRedMax);
      between = between && static_cast<double>(level) >= std::floor(red) && static_cast<double>(level) <= std::ceil(red);
    }
  }
  Check(near, name, "any block of 8 by 8 averages to the color within a 64th of a level");
  Check(between, name, "every pixel is one of the two levels around the color");
}

void TestDarkGray() {
  const char *name = "dither";
  using namespace av::rgb565;
  // #232323, the middle of the boot screen's gradient, lies a quarter of the
  // way from red's level 4 to 5; rounded it would be 4 everywhere.
  const FineColor gray{.red = 0x2300, .green = 0x2300, .blue = 0x2300};
  const double red = MeanLevel(gray, 0, 0, kRedShift, kRedMax);
  Check(red > 4.2 && red < 4.3, name, "#232323 mixes red's levels 4 and 5 a quarter of the way");
  Check(Dithered565(gray, {.column = 5, .row = 9}) == Dithered565(gray, {.column = 5 + kBlock, .row = 9 + kBlock}), name, "the same place in another block draws the same");
}

}  // namespace

int main() {
  TestOnALevel();
  TestMeans();
  TestDarkGray();
  return prvsly::test::Finish();
}
