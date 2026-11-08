//
// boot_picture_test.cpp
//
// Tests one frame of the boot screen drawn (interface/boot/boot_picture.hpp):
// black under everything, the board a quarter of its height above the middle
// of the rows at its column, its streaks squeezed into the columns before it
// from the trail's left half, the wordmark centered under it, and what shows
// nothing drawn as nothing.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/boot/boot_picture.hpp"
#include "core/memory/span_at.hpp"
#include "core/testing/check.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace {

using prvsly::boot::DrawFrame;
using prvsly::boot::Frame;
using prvsly::boot::kWordmarkGap;
using prvsly::nextstep::Color565;
using prvsly::test::Check;

/// The screen's columns.
constexpr int kColumns = 20;
/// Its rows, enough for the board and the wordmark `kWordmarkGap` under it.
constexpr int kRows = 60;

/** @brief A screen of one color and a canvas over it. */
struct Screen {
  /// Its pixels, RGB565, row after row; black until the constructor fills them.
  std::array<std::uint16_t, static_cast<std::size_t>(kColumns) * kRows> pixels{};
  /// A canvas over them.
  prvsly::nextstep::Canvas canvas{pixels, {.width = kColumns, .height = kRows, .pitch = kColumns}};

  /**
   * @brief A screen of one color.
   * @param color The color, as the kit writes it, `0xRRGGBB`.
   */
  explicit Screen(std::uint32_t color) { std::ranges::fill(pixels, Color565(color)); }

  Screen(const Screen &) = delete;             ///< Its canvas points at its own pixels.
  Screen &operator=(const Screen &) = delete;  ///< Likewise.
  Screen(Screen &&) = delete;                  ///< Likewise.
  Screen &operator=(Screen &&) = delete;       ///< Likewise.
  ~Screen() = default;                         ///< Nothing to give back.

  /**
   * @brief One pixel.
   * @param column Its column, inside the screen.
   * @param row Its row, inside the screen.
   * @return The pixel, RGB565.
   */
  [[nodiscard]] std::uint16_t At(int column, int row) const {
    return prvsly::At(std::span{pixels}, (static_cast<std::size_t>(row) * kColumns) + static_cast<std::size_t>(column));
  }
};

/// The test's colors, as the kit writes them and as opaque pixels.
constexpr std::uint32_t kRed = 0xFF0000U;
constexpr std::uint32_t kGreen = 0x00FF00U;
constexpr std::uint32_t kBlue = 0x0000FFU;
constexpr std::uint32_t kWhite = 0xFFFFFFU;
constexpr std::uint32_t kYellow = 0xFFFF00U;
constexpr std::uint32_t kOpaque = 0xFF000000U;

/// A board of two columns, red and green; its trail of four, blue and white
/// beside it and black under it; and a wordmark of three yellow columns.
constexpr std::array<std::uint32_t, 2> kBoardPixels{kOpaque | kRed, kOpaque | kGreen};
constexpr std::array<std::uint32_t, 4> kTrailPixels{kOpaque | kBlue, kOpaque | kWhite, kOpaque, kOpaque};
constexpr std::array<std::uint32_t, 3> kWordmarkPixels{kOpaque | kYellow, kOpaque | kYellow, kOpaque | kYellow};
constexpr prvsly::kit::Picture kBoard{.width = 2, .height = 1, .pixels = kBoardPixels};
constexpr prvsly::kit::Picture kTrail{.width = 4, .height = 1, .pixels = kTrailPixels};
constexpr prvsly::kit::Picture kWordmark{.width = 3, .height = 1, .pixels = kWordmarkPixels};
constexpr prvsly::boot::Scene kScene{.board = &kBoard, .trail = &kTrail, .wordmark = &kWordmark};

/// Where the board's row is on the screen: `(60 - 1) / 2`, half rounding up.
constexpr int kBoardRow = 30;
/// Where it stands in the frames tested.
constexpr int kBoardLeft = 10;
/// Where the wordmark stands: `(20 - 3) / 2`, half rounding up, and its row.
constexpr int kWordmarkLeft = 9;
constexpr int kWordmarkRow = kBoardRow + 1 + kWordmarkGap;

void TestWhole() {
  const char *name = "frame";
  Screen screen{kWhite};
  DrawFrame(screen.canvas, kScene, {.board_left = kBoardLeft, .streak = 2, .board_shown = 1.0, .wordmark_shown = 1.0});
  Check(prvsly::boot::BoardTop(kRows, 1) == kBoardRow, name, "the board stands in the middle of the rows");
  Check(prvsly::boot::BoardTop(100, 40) == 20, name, "the board rises by a quarter of its height");
  Check(screen.At(0, 0) == Color565(0) && screen.At(19, 59) == Color565(0), name, "black under everything");
  Check(screen.At(kBoardLeft, kBoardRow) == Color565(kRed) && screen.At(kBoardLeft + 1, kBoardRow) == Color565(kGreen), name,
        "the board at its column");
  Check(screen.At(kBoardLeft - 2, kBoardRow) == Color565(kBlue) && screen.At(kBoardLeft - 1, kBoardRow) == Color565(kWhite) &&
            screen.At(kBoardLeft - 3, kBoardRow) == Color565(0),
        name, "its streaks, the trail's left half, in the columns before it");
  Check(screen.At(kWordmarkLeft, kWordmarkRow) == Color565(kYellow) && screen.At(kWordmarkLeft + 2, kWordmarkRow) == Color565(kYellow) &&
            screen.At(kWordmarkLeft - 1, kWordmarkRow) == Color565(0),
        name, "the wordmark centered, its gap under the board");
}

void TestSqueezedAndGone() {
  const char *name = "frame";
  Screen squeezed{kWhite};
  DrawFrame(squeezed.canvas, kScene, {.board_left = kBoardLeft, .streak = 1, .board_shown = 1.0, .wordmark_shown = 1.0});
  Check(squeezed.At(kBoardLeft - 1, kBoardRow) == Color565(kWhite) && squeezed.At(kBoardLeft - 2, kBoardRow) == Color565(0), name,
        "streaks squeezed into one column take the trail's pixel under its middle");
  Screen gone{kWhite};
  DrawFrame(gone.canvas, kScene, {.board_left = kBoardLeft, .streak = 0, .board_shown = 0.0, .wordmark_shown = 0.0});
  Check(gone.At(kBoardLeft, kBoardRow) == Color565(0) && gone.At(kBoardLeft - 1, kBoardRow) == Color565(0) &&
            gone.At(kWordmarkLeft, kWordmarkRow) == Color565(0),
        name, "no streaks, and a board and wordmark not shown, leave black");
  Screen empty{kWhite};
  DrawFrame(empty.canvas, {}, {.board_left = kBoardLeft, .streak = 2});
  Check(empty.At(kBoardLeft, kBoardRow) == Color565(0) && empty.At(0, 0) == Color565(0), name, "without a board, black alone");
  Screen wrong{kWhite};
  DrawFrame(wrong.canvas, {.board = &kBoard, .trail = &kWordmark, .wordmark = nullptr}, {.board_left = kBoardLeft, .streak = 2});
  Check(wrong.At(kBoardLeft - 1, kBoardRow) == Color565(0) && wrong.At(kWordmarkLeft, kWordmarkRow) == Color565(0), name,
        "a trail of another size draws no streaks, and no wordmark none");
}

}  // namespace

int main() {
  TestWhole();
  TestSqueezedAndGone();
  return prvsly::test::Finish();
}
