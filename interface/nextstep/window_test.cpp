//
// window_test.cpp
//
// Tests a window of the kit (interface/nextstep/window.hpp) against how
// `design/kit/window.css` lays it out: the frame line, the ledge inside
// it, the bar's rows in an active and an inactive window's color stops,
// the bar a window is dragged by, the close button a click closes it by,
// both buttons from the admin's pictures,
// and the title in white,
// centered, its capitals on the rows WebKit sets them on; and the
// attention panel and the notification panel, its close button at the
// bar's right.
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
#include <span>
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

/** @brief A white screen of `kWidth` by `kHeight` with a window drawn on it. */
struct Screen : prvsly::nextstep::testing::TestScreen<kWidth, kHeight> {
  /**
   * @brief A screen with one window on it.
   * @param title The window's title.
   * @param state Whether it is in front.
   */
  Screen(std::string_view title, WindowState state) : TestScreen(kit::kWhite) { DrawWindow(canvas, kFrame, title, state); }
};

void TestFrame() {
  const Screen screen{"", WindowState::Active};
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
 * @brief Checks the bar's rows against a state's color stops, in a column
 *        clear of the buttons and the title.
 * @param state The window's state.
 * @param stops Its color stops.
 */
void TestBar(WindowState state, std::span<const kit::ColorStop> stops) {
  const Screen screen{"", state};
  constexpr int column = kBarLeft + kit::kTitleInset + kit::kWindowButton + 1;
  const bool rows = std::ranges::all_of(stops, [&screen](const kit::ColorStop &stop) {
    for (int row = stop.start; row < stop.end; ++row) {
      if (screen.At(column, kBarTop + row) != Color565(stop.color)) {
        return false;
      }
    }
    return true;
  });
  Check(rows && screen.At(column, kBarTop - 1) == Color565(kit::kLight) &&
            screen.At(column, kBarTop + kit::kTitleHeight) == Color565(kit::kLight),
        kName, state == WindowState::Active ? "an active bar's rows are its color stops, between the ledge and the face"
                                            : "an inactive bar's rows are its color stops");
}

void TestTitleBarOf() {
  const Rect bar = prvsly::nextstep::TitleBarOf(kFrame);
  Check(bar.left == kBarLeft && bar.top == kBarTop && bar.width == kBarWidth && bar.height == kit::kTitleHeight, kName,
        "the title bar a window is dragged by is the bar drawn, inside the frame line and the ledge");
  const Rect close = prvsly::nextstep::CloseButtonOf(kFrame);
  const Screen screen{"", WindowState::Inactive};
  Check(close.width == kit::kWindowButton && close.height == kit::kWindowButton &&
            screen.Holds(kit::kWbtnClose, {.column = close.left, .row = close.top}),
        kName, "the close button a click closes a window by is the one drawn");
}

void TestButtons() {
  const Screen screen{"", WindowState::Active};
  Check(screen.Holds(kit::kWbtnMini, {.column = kBarLeft + kit::kTitleInset, .row = kButtonTop}), kName,
        "the miniaturize button is the admin's picture, at the bar's left inset and centered in its rows");
  Check(screen.Holds(kit::kWbtnClose, {.column = kBarLeft + kBarWidth - kit::kTitleInset - kit::kWindowButton, .row = kButtonTop}), kName,
        "the close button is the admin's picture, at the bar's right inset");
}

void TestTitle() {
  const Screen screen{"HIH", WindowState::Inactive};
  const int room_left = kBarLeft + kit::kTitleInset + kit::kWindowButton;
  const prvsly::nextstep::testing::Ink title = screen.InkIn(
      {.left = room_left, .top = kBarTop, .width = kBarWidth - (2 * (kit::kTitleInset + kit::kWindowButton)), .height = kit::kTitleBar},
      Color565(kit::kDark), Color565(kit::kWhite));
  Check(title.top == kBarTop + kCapitalTop && title.bottom == kBarTop + kCapitalBottom, kName,
        "the title's capitals stand on the rows WebKit sets them on");
  const int center = kBarLeft + (kBarWidth / 2);
  Check(std::abs(title.left + title.right - (2 * center)) <= 2, kName, "the title is centered in the bar");
}

void TestAttentionPanel() {
  // The shadow lies 4 right and 4 down, as `nx-ask .panel`'s box-shadow.
  constexpr int kShadowOffset = prvsly::nextstep::kPanelShadowOffset;
  Screen screen{"", WindowState::Inactive};
  std::ranges::fill(screen.pixels, Color565(kit::kWhite));
  prvsly::nextstep::DrawAttentionPanel(screen.canvas, kFrame);
  const int right = kFrame.left + kFrame.width - 1;
  const int bottom = kFrame.top + kFrame.height - 1;
  Check(screen.At(kFrame.left, kFrame.top) == Color565(kit::kBlack) && screen.At(right, bottom) == Color565(kit::kBlack) &&
            screen.At(kFrame.left + 20, bottom - 2) == Color565(kit::kLight),
        kName, "an attention panel has the window's frame line and face");
  bool plain_bar = true;
  for (const kit::ColorStop &stop : kit::kTitleActive) {
    for (int row = stop.start; row < stop.end; ++row) {
      plain_bar = plain_bar && screen.At(kBarLeft + kit::kTitleInset + 2, kBarTop + row) == Color565(stop.color) &&
                  screen.At(kBarLeft + (kBarWidth / 2), kBarTop + row) == Color565(stop.color);
    }
  }
  Check(plain_bar, kName, "and the bar of the window in front, with neither button nor title");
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
  Screen screen{"", WindowState::Inactive};
  std::ranges::fill(screen.pixels, Color565(kit::kWhite));
  prvsly::nextstep::DrawNotificationPanel(screen.canvas, kFrame);
  Check(screen.Holds(kit::kWbtnClose, {.column = kBarLeft + kBarWidth - kit::kTitleInset - kit::kWindowButton, .row = kButtonTop}),
        kName, "a notification panel has the window's close button at its bar's right");
  Check(screen.At(kBarLeft + kit::kTitleInset + 2, kBarTop + 1) == Color565(kit::kTitleActive[0].color) &&
            screen.At(kFrame.left + kFrame.width, kFrame.top + kit::kFrameLine + prvsly::nextstep::kPanelShadowOffset) !=
                Color565(kit::kWhite),
        kName, "and an attention panel's bar without the miniaturize button, and its shadow");
}

}  // namespace

int main() {
  TestFrame();
  TestBar(WindowState::Active, kit::kTitleActive);
  TestBar(WindowState::Inactive, kit::kTitleInactive);
  TestTitleBarOf();
  TestButtons();
  TestTitle();
  TestAttentionPanel();
  TestNotificationPanel();
  return prvsly::test::Finish();
}
