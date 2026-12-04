//
// second_notice_test.cpp
//
// Tests the notice on the second display of a NeXT with one screen
// (prvsly_front_draw_second_notice() in emulator/previous/machine/front_calls.h):
// the NeXT's 1120 by 832 picture black all over but for two white lines, each
// line's ink centered across, the pair centered down, and nothing drawn into
// a picture it can't draw into.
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
/// The rows one line's ink may take at most: `48`, twice its size, so each
/// band of ink is one line and not a wrapped paragraph.
constexpr int kInkRowsMax = 48;
/// The lines the notice has: `2`, one sentence each.
constexpr std::size_t kNoticeLines = 2;
/// How far the two lines' ink may stand off the middle down, in pixels: `6`.
/// The line boxes are centered, and each keeps room under its baseline for
/// descenders, so the ink sits about `4.5` pixels below the middle.
constexpr int kDownSlack = 6;

/** @brief Where the ink of a band of rows lies: its outermost pixels not black. */
struct Ink {
  int left = kNextWidth;   ///< The leftmost column; `kNextWidth` without ink.
  int right = -1;          ///< The rightmost; `-1` without ink.
  int top = kNextHeight;   ///< The top row; `kNextHeight` without ink.
  int bottom = -1;         ///< The bottom row; `-1` without ink.
};

/** @brief The notice's ink: one `Ink` for each band of rows with ink, from the top. */
struct Notice {
  std::vector<Ink> lines;  ///< The bands, each rows with ink between rows without; empty by default.
  bool other = false;      ///< Whether a pixel was left untouched; `false` by default.
};

/**
 * @brief Whether a pixel of the picture is ink, anything but black.
 * @param pixels The picture, `kNextWidth` pixels a row.
 * @param row The pixel's row.
 * @param column Its column.
 * @return `true` if it is not black.
 */
bool IsInk(const std::vector<std::uint16_t> &pixels, int row, int column) {
  return pixels.at(static_cast<std::size_t>(row) * kNextWidth + static_cast<std::size_t>(column)) !=
         Color565(prvsly::kit::kBlack);
}

/**
 * @brief Finds the bands of ink the notice drew.
 * @param pixels The picture, `kNextWidth` pixels a row.
 * @return The bands from the top, and whether a pixel was left untouched.
 */
Notice NoticeOf(const std::vector<std::uint16_t> &pixels) {
  Notice notice;
  notice.other = std::ranges::count(pixels, kUntouched) > 0;
  bool in_band = false;
  for (int row = 0; row < kNextHeight; ++row) {
    bool row_ink = false;
    for (int column = 0; column < kNextWidth; ++column) {
      if (!IsInk(pixels, row, column)) {
        continue;
      }
      if (!row_ink && !in_band) {
        notice.lines.emplace_back();
      }
      row_ink = true;
      Ink &ink = notice.lines.back();
      ink.left = std::min(ink.left, column);
      ink.right = std::max(ink.right, column);
      ink.top = std::min(ink.top, row);
      ink.bottom = std::max(ink.bottom, row);
    }
    in_band = row_ink;
  }
  return notice;
}

void TestNotice() {
  std::vector<std::uint16_t> pixels(static_cast<std::size_t>(kNextWidth) * kNextHeight, kUntouched);
  prvsly_front_draw_second_notice(pixels.data(), kNextWidth, kNextWidth, kNextHeight);
  const Notice notice = NoticeOf(pixels);
  Check(!notice.other, kName, "the picture is black all over but for the notice's ink");
  Check(notice.lines.size() == kNoticeLines, kName, "the notice is two lines");
  if (notice.lines.size() != kNoticeLines) {
    return;
  }
  for (const Ink &ink : notice.lines) {
    Check(std::abs((ink.left + ink.right + 1) - kNextWidth) <= kCenterSlack * 2, kName, "each line is centered across");
    Check(ink.bottom - ink.top < kInkRowsMax, kName, "each band of ink is one line");
  }
  const int top = notice.lines.front().top;
  const int bottom = notice.lines.back().bottom;
  Check(std::abs((top + bottom + 1) - kNextHeight) <= kDownSlack * 2, kName, "the two lines are centered down");
  Check(std::ranges::count(pixels, Color565(prvsly::kit::kWhite)) > 0, kName, "the lines are white");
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
