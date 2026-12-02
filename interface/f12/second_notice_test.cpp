//
// second_notice_test.cpp
//
// Tests the notice on the second display of a NeXT with one screen
// (prvsly_front_draw_second_notice() in emulator/previous/machine/front_calls.h):
// the NeXT's 1120 by 832 picture black all over but for one white line, the
// line's ink centered across and down, and nothing drawn into a picture it
// can't draw into.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "emulator/previous/machine/front_calls.h"

#include "interface/nextstep/canvas.hpp"

#include "core/testing/check.hpp"

#include "prvsly_kit_tokens.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace {

using prvsly::nextstep::Color565;
using prvsly::test::Check;

constexpr const char *kName = "second notice";
/// The NeXT's picture's width: `1120`.
constexpr int kNextWidth = 1120;
/// Its height: `832` rows.
constexpr int kNextHeight = 832;
/// A pixel no drawing leaves: pure red, which no mix of black and white is.
constexpr std::uint16_t kUntouched = 0xF800;
/// How far the line's ink may stand off the middle, in pixels: `2`, for the
/// rounding of its baseline and of where its glyphs start and end.
constexpr int kCenterSlack = 2;
/// The rows the line's ink may take at most: `48`, twice its size, so one
/// line and not a wrapped paragraph is drawn.
constexpr int kInkRowsMax = 48;

/** @brief Where the ink of a picture lies: its outermost pixels not black. */
struct Ink {
  int left = kNextWidth;   ///< The leftmost column; `kNextWidth` without ink.
  int right = -1;          ///< The rightmost; `-1` without ink.
  int top = kNextHeight;   ///< The top row; `kNextHeight` without ink.
  int bottom = -1;         ///< The bottom row; `-1` without ink.
  bool other = false;      ///< Whether a pixel is neither black nor ink of white; `false` by default.
};

/**
 * @brief Finds where the notice drew ink.
 * @param pixels The picture, `kNextWidth` pixels a row.
 * @return The ink's edges, and whether a pixel was left untouched.
 */
Ink InkOf(const std::vector<std::uint16_t> &pixels) {
  Ink ink;
  const std::uint16_t black = Color565(prvsly::kit::kBlack);
  for (int row = 0; row < kNextHeight; ++row) {
    for (int column = 0; column < kNextWidth; ++column) {
      const std::uint16_t pixel = pixels.at(static_cast<std::size_t>(row) * kNextWidth + static_cast<std::size_t>(column));
      if (pixel == kUntouched) {
        ink.other = true;
      }
      if (pixel == black) {
        continue;
      }
      ink.left = std::min(ink.left, column);
      ink.right = std::max(ink.right, column);
      ink.top = std::min(ink.top, row);
      ink.bottom = std::max(ink.bottom, row);
    }
  }
  return ink;
}

void TestNotice() {
  std::vector<std::uint16_t> pixels(static_cast<std::size_t>(kNextWidth) * kNextHeight, kUntouched);
  prvsly_front_draw_second_notice(pixels.data(), kNextWidth, kNextWidth, kNextHeight);
  const Ink ink = InkOf(pixels);
  Check(!ink.other && ink.right >= ink.left, kName, "the picture is black all over, with the line's ink in it");
  Check(std::abs((ink.left + ink.right + 1) - kNextWidth) <= kCenterSlack * 2, kName, "the line is centered across");
  Check(std::abs((ink.top + ink.bottom + 1) - kNextHeight) <= kCenterSlack * 2 * 2, kName,
        "the line is centered down");
  Check(ink.bottom - ink.top < kInkRowsMax, kName, "the notice is one line");
  Check(std::ranges::count(pixels, Color565(prvsly::kit::kWhite)) > 0, kName, "the line is white");
}

void TestRefused() {
  std::vector<std::uint16_t> pixels(static_cast<std::size_t>(kNextWidth) * kNextHeight, kUntouched);
  prvsly_front_draw_second_notice(nullptr, kNextWidth, kNextWidth, kNextHeight);
  prvsly_front_draw_second_notice(pixels.data(), kNextWidth - 1, kNextWidth, kNextHeight);
  prvsly_front_draw_second_notice(pixels.data(), kNextWidth, 0, kNextHeight);
  prvsly_front_draw_second_notice(pixels.data(), kNextWidth, kNextWidth, 0);
  Check(std::ranges::all_of(pixels, [](std::uint16_t pixel) { return pixel == kUntouched; }), kName,
        "a picture it can't draw into is left as it is");
}

}  // namespace

int main() {
  TestNotice();
  TestRefused();
  return prvsly::test::Finish();
}
