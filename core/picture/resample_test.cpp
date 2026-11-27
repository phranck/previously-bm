//
// resample_test.cpp
//
// Tests a picture resized with a tent filter (core/picture/resample.hpp): at
// its own size the result is the picture premultiplied, halved two pixels
// become their mean, a transparent pixel's color never bleeds into its
// neighbor, doubled the pixels between two blend them by distance, and a
// picture or a size that can't be taken gives nothing.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/picture/resample.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstdint>
#include <cstdlib>

namespace {

using av::ArgbPicture;
using av::FinePixel;
using av::Resample;
using prvsly::test::Check;

/// Opaque white, opaque black, opaque red, and green with no opacity.
constexpr std::uint32_t kWhite = 0xFFFFFFFFU;
constexpr std::uint32_t kBlack = 0xFF000000U;
constexpr std::uint32_t kRed = 0xFFFF0000U;
constexpr std::uint32_t kClearGreen = 0x0000FF00U;
/// A half transparent gray, `0x80` of opacity over `0x60`.
constexpr std::uint32_t kHalfGray = 0x80606060U;
/// The most a fine channel may be off its exact value: `1`, from rounding.
constexpr int kRounding = 1;

/**
 * @brief Whether a fine channel is a value, within rounding.
 * @param fine The channel.
 * @param exact The value, times `256`.
 * @return `true` within `kRounding`.
 */
bool Near(std::uint16_t fine, int exact) { return std::abs(static_cast<int>(fine) - exact) <= kRounding; }

void TestOwnSize() {
  const char *name = "resample";
  constexpr std::array kPixels{kWhite, kHalfGray};
  std::array<FinePixel, 2> to{};
  Check(Resample({.width = 2, .height = 1, .pixels = kPixels}, to, 2, 1), name, "a picture at its own size");
  Check(to[0].alpha == 0xFF00 && to[0].color.red == 0xFF00 && to[0].color.blue == 0xFF00, name, "keeps an opaque pixel");
  // 0x60 at 0x80 of 0xFF's opacity, premultiplied: 0x60 * 0x80 / 0xFF * 256.
  Check(Near(to[1].alpha, 0x8000) && Near(to[1].color.green, (0x60 * 0x80 * 256) / 0xFF), name,
        "and a half transparent one premultiplied");
}

void TestHalved() {
  const char *name = "resample";
  constexpr std::array kPixels{kWhite, kBlack};
  std::array<FinePixel, 1> to{};
  Check(Resample({.width = 2, .height = 1, .pixels = kPixels}, to, 1, 1) && Near(to[0].color.red, 0x7F80) &&
            to[0].alpha == 0xFF00,
        name, "white and black halved are their mean gray");
  constexpr std::array kEdge{kRed, kClearGreen};
  Check(Resample({.width = 2, .height = 1, .pixels = kEdge}, to, 1, 1) && to[0].color.green == 0 && Near(to[0].alpha, 0x7F80) &&
            Near(to[0].color.red, 0x7F80),
        name, "a transparent pixel adds none of its color, only its lack of opacity");
}

void TestDoubled() {
  const char *name = "resample";
  constexpr std::array kPixels{kBlack, kWhite};
  std::array<FinePixel, 4> to{};
  Check(Resample({.width = 2, .height = 1, .pixels = kPixels}, to, 4, 1), name, "black and white doubled");
  // The result's middles fall at -0.25, 0.25, 0.75 and 1.25 source pixels.
  Check(to[0].color.red == 0 && Near(to[1].color.red, 0x3FC0) && Near(to[2].color.red, 0xBF40) && to[3].color.red == 0xFF00, name,
        "blend the two by distance between their middles, and keep each at its own end");
  constexpr std::array kColumn{kBlack, kWhite};
  std::array<FinePixel, 4> down{};
  Check(Resample({.width = 1, .height = 2, .pixels = kColumn}, down, 1, 4) && down[0].color.red == 0 && Near(down[1].color.red, 0x3FC0) &&
            down[3].color.red == 0xFF00,
        name, "and down as across");
}

void TestRefused() {
  const char *name = "resample";
  constexpr std::array kPixels{kWhite, kBlack};
  std::array<FinePixel, 2> to{};
  to[0].alpha = 1;
  Check(!Resample({.width = 3, .height = 1, .pixels = kPixels}, to, 2, 1) && to[0].alpha == 1, name,
        "a picture whose pixels aren't its size gives nothing and leaves the result");
  Check(!Resample({.width = 2, .height = 1, .pixels = kPixels}, to, 1, 1), name, "nor a result of another size");
  Check(!Resample({.width = 2, .height = 1, .pixels = kPixels}, to, 0, 2) && !Resample({}, to, 2, 1), name,
        "nor a side below 1");
}

void TestEnlarged() {
  const char *name = "enlarge";
  constexpr std::array kPixels{kBlack, kHalfGray};
  std::array<FinePixel, 8> to{};
  Check(av::Enlarge({.width = 2, .height = 1, .pixels = kPixels}, 2, to), name, "two pixels doubled");
  Check(to[0].alpha == 0xFF00 && to[1].alpha == 0xFF00 && to[4].alpha == 0xFF00 && to[5].alpha == 0xFF00 && to[0].color.red == 0,
        name, "the first drawn as a square of 2 by 2");
  Check(Near(to[2].alpha, 0x8000) && to[3].alpha == to[2].alpha && to[6].alpha == to[2].alpha && to[7].alpha == to[2].alpha, name,
        "the second beside it, premultiplied, with no blend between");
  Check(!av::Enlarge({.width = 2, .height = 1, .pixels = kPixels}, 0, to) &&
            !av::Enlarge({.width = 2, .height = 1, .pixels = kPixels}, 3, to),
        name, "a multiple below 1 or a result of another size gives nothing");
}

}  // namespace

int main() {
  TestOwnSize();
  TestHalved();
  TestDoubled();
  TestRefused();
  TestEnlarged();
  return prvsly::test::Finish();
}
