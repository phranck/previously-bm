//
// window_test.cpp
//
// Tests a window of the kit (interface/nextstep/window.hpp) against how
// NeXTSTEP 3.3 draws one, measured in a screen grab of next500
// (2026-12-03), and how `design/kit/window.css` lays it out: the frame
// line, the bar's columns in the key, the main and an ordinary window, its
// left column and its right end, the bar a window is dragged by, the close
// button a click closes it by, both buttons from the admin's pictures, and
// the title in one bit, centered, its capitals on the rows WebKit sets them
// on; and the attention panel and the notification panel, its close button
// at the bar's right.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "interface/nextstep/test_screen.hpp"
#include "interface/nextstep/window.hpp"

#include "prvsly_kit_pictures.hpp"
#include "prvsly_kit_tokens.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string_view>

namespace {

namespace kit = prvsly::kit;
using prvsly::nextstep::Canvas;
using prvsly::nextstep::Color565;
using prvsly::nextstep::DrawWindow;
using prvsly::nextstep::Rect;
using prvsly::nextstep::WindowState;
using prvsly::test::Check;

constexpr const char *kName = "nextstep window";
constexpr int kWidth = 160;  ///< The test screen's columns.
constexpr int kHeight = 60;  ///< Its rows.
/// The window, clear of the screen's edges on every side.
constexpr Rect kFrame{.left = 4, .top = 3, .width = 150, .height = 50};
/// Where the bar begins, in from the frame's corner: the frame line and the
/// ledge, as `nx-window`'s border and the bar's margin.
constexpr int kBarLeft = kFrame.left + kit::kFrameLine + kit::kTitleLedge;
constexpr int kBarTop = kFrame.top + kit::kFrameLine + kit::kTitleLedge;
/// The bar's width: the frame less its line and ledge on both sides.
constexpr int kBarWidth = kFrame.width - (2 * (kit::kFrameLine + kit::kTitleLedge));
/// Where both buttons' top row is: centered in the bar above its shadow.
constexpr int kButtonTop = kBarTop + ((kit::kTitleBar - kit::kWindowButton) / 2);
/// The rows of the title's capitals below the bar's top, as WebKit set
/// "HIH" in a window's bar in TeX Gyre Heros: `5` to `13`.
constexpr int kCapitalTop = 5;
constexpr int kCapitalBottom = 13;

/** @brief A bar's colors in one state, `0xRRGGBB` each. */
struct BarColors {
  std::uint32_t light = 0;   ///< The lit line along its top and down its left.
  std::uint32_t face = 0;    ///< Its face.
  std::uint32_t shadow = 0;  ///< The row under the face and the column at its right end.
  std::uint32_t text = 0;    ///< Its title.
};

/// What NeXTSTEP 3.3 draws, measured in a screen grab of next500
/// (2026-12-03) and the printed guide's figures: the key window K, L, 19 K,
/// D, K under a white title.
constexpr BarColors kKeyBar{.light = kit::kLight, .face = kit::kBlack, .shadow = kit::kDark, .text = kit::kWhite};
/// The main window while a panel is key: K, L, 19 D, K, K, a white title.
constexpr BarColors kMainBar{.light = kit::kLight, .face = kit::kDark, .shadow = kit::kBlack, .text = kit::kWhite};
/// Every other window: K, W, 19 L, D, K, a black title.
constexpr BarColors kOrdinaryBar{.light = kit::kWhite, .face = kit::kLight, .shadow = kit::kDark, .text = kit::kBlack};

/// Rows below the frame's top row T, as measured: the lit line at T+1, the
/// face from T+2 to T+20, the shadow row at T+21, the black foot at T+22, and
/// the window's face from T+23.
constexpr int kLitRow = 1;
constexpr int kFaceTop = 2;        ///< As `kLitRow`.
constexpr int kShadowRow = 21;     ///< As `kLitRow`.
constexpr int kFootRow = 22;       ///< As `kLitRow`.
constexpr int kContentRow = 23;    ///< As `kLitRow`.

/** @brief A white screen of `kWidth` by `kHeight` with a window drawn on it. */
struct Screen : prvsly::nextstep::testing::TestScreen<kWidth, kHeight> {
  /**
   * @brief A screen with one window on it.
   * @param title The window's title.
   * @param state The state its title bar is drawn in.
   */
  Screen(std::string_view title, WindowState state) : TestScreen(kit::kWhite) { DrawWindow(canvas, kFrame, title, state); }
};

void TestFrame() {
  const Screen screen{"", WindowState::Key};
  const std::uint16_t black = Color565(kit::kBlack);
  const int right = kFrame.left + kFrame.width - 1;
  const int bottom = kFrame.top + kFrame.height - 1;
  Check(screen.At(kFrame.left, kFrame.top) == black && screen.At(right, kFrame.top + 30) == black &&
            screen.At(kFrame.left + 40, bottom) == black && screen.At(kFrame.left, bottom) == black,
        kName, "the frame line runs round the window, corners included");
  Check(screen.At(kFrame.left - 1, kFrame.top) == Color565(kit::kWhite) && screen.At(right + 1, bottom + 1) == Color565(kit::kWhite),
        kName, "nothing is drawn outside the frame");
  Check(screen.At(kFrame.left + kit::kFrameLine, kFrame.top + kit::kFrameLine) == Color565(kit::kLight) &&
            screen.At(kFrame.left + 20, bottom - 2) == Color565(kit::kLight),
        kName, "the ledge and the face are the window's gray");
}

/**
 * @brief Whether a column of a screen holds one color from a row to a row.
 * @param screen The screen.
 * @param column The column.
 * @param rows The first row and the row after the last, below the frame's top.
 * @param color The color, `0xRRGGBB`.
 * @return `true` if every pixel there is the color.
 */
bool ColumnHolds(const Screen &screen, int column, std::array<int, 2> rows, std::uint32_t color) {
  for (int row = rows[0]; row < rows[1]; ++row) {
    if (screen.At(column, kFrame.top + row) != Color565(color)) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Checks a bar's columns against what NeXTSTEP 3.3 draws: its middle,
 *        clear of the buttons and the title, its left column F+1 and its
 *        right end R-1.
 * @param state The window's state.
 * @param colors What NeXTSTEP draws in that state.
 * @param what The three checks' words: the middle's, the left column's and
 *        the right end's.
 */
void TestBar(WindowState state, const BarColors &colors, const std::array<const char *, 3> &what) {
  const Screen screen{"", state};
  constexpr int kMiddle = kBarLeft + kit::kTitleInset + kit::kWindowButton + 1;
  constexpr int kLeft = kFrame.left + 1;
  constexpr int kRight = kFrame.left + kFrame.width - 2;
  Check(screen.At(kMiddle, kFrame.top) == Color565(kit::kBlack) && ColumnHolds(screen, kMiddle, {kLitRow, kFaceTop}, colors.light) &&
            ColumnHolds(screen, kMiddle, {kFaceTop, kShadowRow}, colors.face) &&
            ColumnHolds(screen, kMiddle, {kShadowRow, kFootRow}, colors.shadow) &&
            ColumnHolds(screen, kMiddle, {kFootRow, kContentRow}, kit::kBlack) &&
            ColumnHolds(screen, kMiddle, {kContentRow, kContentRow + 1}, kit::kLight),
        kName, what[0]);
  Check(ColumnHolds(screen, kLeft, {kLitRow, kFootRow}, colors.light) && ColumnHolds(screen, kLeft, {kFootRow, kContentRow}, kit::kBlack), kName, what[1]);
  Check(ColumnHolds(screen, kRight, {kLitRow, kFaceTop}, colors.light) && ColumnHolds(screen, kRight, {kFaceTop, kFootRow}, colors.shadow) &&
            ColumnHolds(screen, kRight, {kFootRow, kContentRow}, kit::kBlack),
        kName, what[2]);
}

void TestTitleBarOf() {
  const Rect bar = prvsly::nextstep::TitleBarOf(kFrame);
  Check(bar.left == kBarLeft && bar.top == kBarTop && bar.width == kBarWidth && bar.height == kit::kTitleHeight, kName,
        "the title bar a window is dragged by is the bar's face and shadow, inside the frame line and the lit line");
  const Rect close = prvsly::nextstep::CloseButtonOf(kFrame);
  const Screen screen{"", WindowState::Ordinary};
  Check(close.width == kit::kWindowButton && close.height == kit::kWindowButton &&
            screen.Holds(kit::kWbtnClose, {.column = close.left, .row = close.top}),
        kName, "the close button a click closes a window by is the one drawn");
}

void TestButtons() {
  const Screen screen{"", WindowState::Key};
  Check(screen.Holds(kit::kWbtnMini, {.column = kBarLeft + kit::kTitleInset, .row = kButtonTop}), kName,
        "the miniaturize button is the admin's picture, at the bar's left inset and centered in its rows");
  Check(screen.Holds(kit::kWbtnClose, {.column = kBarLeft + kBarWidth - kit::kTitleInset - kit::kWindowButton, .row = kButtonTop}), kName,
        "the close button is the admin's picture, at the bar's right inset");
}

/**
 * @brief Checks a bar's title: in the state's text color and nothing else,
 *        one bit as NeXTSTEP draws it, its capitals on the rows WebKit sets
 *        them on, centered.
 * @param state The window's state.
 * @param colors What NeXTSTEP draws in that state.
 * @param what The check's words.
 */
void TestTitle(WindowState state, const BarColors &colors, const char *what) {
  const Screen screen{"HIH", state};
  const int room_left = kBarLeft + kit::kTitleInset + kit::kWindowButton;
  const prvsly::nextstep::testing::Ink title = screen.InkIn(
      {.left = room_left, .top = kBarTop, .width = kBarWidth - (2 * (kit::kTitleInset + kit::kWindowButton)), .height = kit::kTitleBar},
      Color565(colors.face), Color565(colors.text));
  const int center = kBarLeft + (kBarWidth / 2);
  Check(title.bottom >= title.top && !title.other && title.top == kBarTop + kCapitalTop && title.bottom == kBarTop + kCapitalBottom &&
            std::abs(title.left + title.right - (2 * center)) <= 2,
        kName, what);
}

/**
 * @brief Whether a panel's bar is the key window's, with neither button nor
 *        title: its middle as `TestBar()` reads it, in two columns.
 * @param screen The screen the panel is drawn on at `kFrame`.
 * @param columns The two columns, clear of a close button.
 * @return `true` if both are.
 */
bool KeyBarIn(const Screen &screen, std::array<int, 2> columns) {
  return std::ranges::all_of(columns, [&screen](int column) {
    return ColumnHolds(screen, column, {kLitRow, kFaceTop}, kKeyBar.light) && ColumnHolds(screen, column, {kFaceTop, kShadowRow}, kKeyBar.face) &&
           ColumnHolds(screen, column, {kShadowRow, kFootRow}, kKeyBar.shadow) && ColumnHolds(screen, column, {kFootRow, kContentRow}, kit::kBlack);
  });
}

void TestAttentionPanel() {
  // The shadow lies 4 right and 4 down, as `nx-ask .panel`'s box-shadow.
  constexpr int kShadowOffset = prvsly::nextstep::kPanelShadowOffset;
  Screen screen{"", WindowState::Ordinary};
  std::ranges::fill(screen.pixels, Color565(kit::kWhite));
  prvsly::nextstep::DrawAttentionPanel(screen.canvas, kFrame);
  const int right = kFrame.left + kFrame.width - 1;
  const int bottom = kFrame.top + kFrame.height - 1;
  Check(screen.At(kFrame.left, kFrame.top) == Color565(kit::kBlack) && screen.At(right, bottom) == Color565(kit::kBlack) &&
            screen.At(kFrame.left + 20, bottom - 2) == Color565(kit::kLight),
        kName, "an attention panel has the window's frame line and face");
  Check(KeyBarIn(screen, {kBarLeft + kit::kTitleInset + 2, kBarLeft + (kBarWidth / 2)}), kName,
        "and the key window's bar, with neither button nor title");
  const std::uint16_t shade = screen.At(right + 1, kFrame.top + kShadowOffset);
  Check(shade != Color565(kit::kWhite) && screen.At(right + kShadowOffset, bottom + kShadowOffset) == shade &&
            screen.At(kFrame.left + kShadowOffset, bottom + 1) == shade,
        kName, "its shadow darkens a strip down its right and one along its foot");
  Check(screen.At(right + 1, kFrame.top + kShadowOffset - 1) == Color565(kit::kWhite) &&
            screen.At(kFrame.left + kShadowOffset - 1, bottom + 1) == Color565(kit::kWhite) &&
            screen.At(right + kShadowOffset + 1, bottom) == Color565(kit::kWhite),
        kName, "four pixels off the panel and no further");
}

void TestNotificationPanel() {
  Screen screen{"", WindowState::Ordinary};
  std::ranges::fill(screen.pixels, Color565(kit::kWhite));
  prvsly::nextstep::DrawNotificationPanel(screen.canvas, kFrame);
  Check(screen.Holds(kit::kWbtnClose, {.column = kBarLeft + kBarWidth - kit::kTitleInset - kit::kWindowButton, .row = kButtonTop}),
        kName, "a notification panel has the window's close button at its bar's right");
  Check(KeyBarIn(screen, {kBarLeft + kit::kTitleInset + 2, kBarLeft + (kBarWidth / 2)}) &&
            screen.At(kFrame.left + kFrame.width, kFrame.top + kit::kFrameLine + prvsly::nextstep::kPanelShadowOffset) !=
                Color565(kit::kWhite),
        kName, "and the key window's bar without the miniaturize button, and its shadow");
}

}  // namespace

int main() {
  TestFrame();
  TestBar(WindowState::Key, kKeyBar,
          {"a key window's bar is K, L, 19 K, D, K", "its left column F+1 is L down to T+21, then K",
           "its right end R-1 is L, then D down to T+21, then K"});
  TestBar(WindowState::Main, kMainBar,
          {"a main window's bar is K, L, 19 D, K, K", "its left column F+1 is L down to T+21, then K",
           "its right end R-1 is L, then K"});
  TestBar(WindowState::Ordinary, kOrdinaryBar,
          {"an ordinary window's bar is K, W, 19 L, D, K", "its left column F+1 is W down to T+21, then K",
           "its right end R-1 is W, then D down to T+21, then K"});
  TestTitleBarOf();
  TestButtons();
  TestTitle(WindowState::Key, kKeyBar, "a key window's title is white in one bit, on the rows WebKit sets it, centered");
  TestTitle(WindowState::Main, kMainBar, "a main window's title is white in one bit");
  TestTitle(WindowState::Ordinary, kOrdinaryBar, "an ordinary window's title is black in one bit");
  TestAttentionPanel();
  TestNotificationPanel();
  return prvsly::test::Finish();
}
