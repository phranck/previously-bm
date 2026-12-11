//
// moving_test.cpp
//
// Tests the kit's two controls with a knob that moves (interface/nextstep/
// slider.hpp and scroller.hpp) against how WebKit draws `nx-slider` and
// `nx-scroller` with the kit (Playwright 1.64.1): where the trough and its
// edge, the knob, the scroller knob's dimple, the ticks' lines, the arrows
// and the checker fall, a knob scrolled to a fraction, and a scroller with
// nothing to scroll.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "interface/nextstep/scroller.hpp"
#include "interface/nextstep/slider.hpp"
#include "interface/nextstep/test_screen.hpp"

#include "prvsly_kit_pictures.hpp"
#include "prvsly_kit_tokens.hpp"

#include <array>
#include <string_view>

namespace {

namespace kit = prvsly::kit;
using prvsly::nextstep::Color565;
using prvsly::nextstep::Rect;
using prvsly::nextstep::testing::Ink;
using prvsly::test::Check;

constexpr const char *kName = "nextstep slider and scroller";
using Screen = prvsly::nextstep::testing::TestScreen<500, 220>;
/// The memory slider of the Control Board's mockup, on its third step.
constexpr std::array<std::string_view, 5> kTicks{"8", "16", "32", "64", "128"};
/// A list in a scroller 120 tall: 200 of content in 117 of view.
constexpr Rect kScroller{.left = 10, .top = 80, .width = 230, .height = 120};
constexpr int kContent = 200;

/**
 * @brief Whether one column of a few rows is all one color.
 * @param screen The screen.
 * @param column The column.
 * @param top The first row.
 * @param bottom The row after the last.
 * @param color The color, RGB565.
 * @return Whether every one of those pixels is it.
 */
bool Column(const Screen &screen, int column, int top, int bottom, std::uint16_t color) {
  for (int row = top; row < bottom; ++row) {
    if (screen.At(column, row) != color) {
      return false;
    }
  }
  return true;
}

/**
 * @brief Whether any pixel of a box is one color.
 * @param screen The screen.
 * @param box The box.
 * @param color The color, RGB565.
 * @return Whether at least one of its pixels is it.
 */
bool HasColor(const Screen &screen, const Rect &box, std::uint16_t color) {
  for (int row = box.top; row < box.top + box.height; ++row) {
    for (int column = box.left; column < box.left + box.width; ++column) {
      if (screen.At(column, row) == color) {
        return true;
      }
    }
  }
  return false;
}

void TestSlider() {
  Screen screen{kit::kLight};
  prvsly::nextstep::DrawSlider(screen.canvas, {.left = 10, .top = 10, .width = 300, .height = prvsly::nextstep::SliderHeight()},
                               {.ticks = kTicks, .at = 2, .unit = "MB"});
  Check(prvsly::nextstep::SliderHeight() == 30, kName, "a slider is 30 tall: the ticks' line, the gap and the trough");
  Check(screen.At(33, 24) == Color565(kit::kBlack) && screen.At(309, 24) == Color565(kit::kBlack) &&
            screen.At(33, 39) == Color565(kit::kBlack) && screen.At(309, 30) == Color565(kit::kWhite) &&
            screen.At(100, 39) == Color565(kit::kWhite) && screen.At(32, 30) == Color565(kit::kLight),
        kName, "the trough's slot runs from 33 to 309, black on the top and left and at both far corners, white below and right");
  Check(screen.At(34, 25) == Color565(kit::kDark) && screen.At(35, 25) == Color565(kit::kLight) && screen.At(34, 26) == Color565(kit::kLight),
        kName, "the checker inside the slot starts dark at its top left, as NeXTSTEP's slider does");
  Check(screen.Holds(kit::kSliderKnob, {.column = 162, .row = 25}) && screen.At(161, 30) != Color565(kit::kWhite), kName,
        "the knob is NeXTSTEP's picture at 162, where WebKit puts it");
  Check(Column(screen, 43, 22, 24, Color565(kit::kDark)) && screen.At(42, 22) == Color565(kit::kLight) &&
            Column(screen, 107, 22, 24, Color565(kit::kDark)) && Column(screen, 172, 22, 24, Color565(kit::kDark)) &&
            Column(screen, 236, 22, 24, Color565(kit::kDark)) && Column(screen, 301, 22, 24, Color565(kit::kDark)),
        kName, "the ticks' lines stand at 43, 107, 172, 236 and 301, each middle put on a pixel");
  Check(screen.At(43, 24) == Color565(kit::kBlack) && screen.At(172, 24) == Color565(kit::kBlack) &&
            screen.At(301, 24) == Color565(kit::kBlack),
        kName, "the trough's top line runs on under each tick's line, as WebKit paints the trough over the ticks");
  const Ink chosen = screen.InkIn({.left = 160, .top = 10, .width = 24, .height = 12}, Color565(kit::kLight), Color565(kit::kBlack));
  const Ink other = screen.InkIn({.left = 36, .top = 10, .width = 16, .height = 12}, Color565(kit::kLight), Color565(kit::kDark));
  const auto has_black = [&screen](int left, int width) {
    return HasColor(screen, {.left = left, .top = 10, .width = width, .height = 12}, Color565(kit::kBlack));
  };
  // The figures are round at their foot, which dips a smoothed row below the
  // baseline WebKit stands them on, so their last ink is 19 or 20.
  const auto on_baseline = [](const Ink &ink) { return ink.bottom == 19 || ink.bottom == 20; };
  Check(on_baseline(chosen) && chosen.left == 166 && on_baseline(other) && has_black(160, 24) && !has_black(36, 16), kName,
        "the chosen step's figure is black and the others dark gray, standing where WebKit sets them");

  // A click takes the step whose tick is nearest: the lines at 107, 172 and
  // 236 are steps 1, 2 and 3.
  const Rect box{.left = 10, .top = 10, .width = 300, .height = prvsly::nextstep::SliderHeight()};
  const prvsly::nextstep::SliderView slider{.ticks = kTicks, .unit = "MB"};
  const auto step_at = [&](float column) { return prvsly::nextstep::SliderStepAt(box, slider, column); };
  Check(step_at(107.0F) == 1 && step_at(172.0F) == 2 && step_at(236.0F) == 3 && step_at(150.0F) == 2 && step_at(130.0F) == 1,
        kName, "a click takes the step whose tick stands nearest");
  Check(step_at(0.0F) == 0 && step_at(499.0F) == 4 &&
            prvsly::nextstep::SliderStepAt(box, {.ticks = std::span{kTicks}.first(1)}, 300.0F) == 0,
        kName, "and the first or the last beyond them, and none on a slider of one step");
}

void TestDisabledSlider() {
  Screen screen{kit::kLight};
  prvsly::nextstep::DrawSlider(screen.canvas, {.left = 10, .top = 10, .width = 300, .height = prvsly::nextstep::SliderHeight()},
                               {.ticks = kTicks, .at = 2, .unit = "MB", .disabled = true});
  const Rect figure{.left = 160, .top = 10, .width = 24, .height = 12};
  const Ink drawn = screen.InkIn(figure, Color565(kit::kLight), Color565(kit::kDark));
  Check(drawn.bottom >= figure.top && !HasColor(screen, figure, Color565(kit::kBlack)), kName,
        "a disabled slider draws its chosen figure dark gray, as the others");
  Check(screen.Holds(kit::kSliderKnob, {.column = 162, .row = 25}), kName, "and its knob where it stands, the same picture");
  Check(!HasColor(screen, {.left = 34, .top = 25, .width = 120, .height = 14}, Color565(kit::kDark)) &&
            screen.At(33, 30) == Color565(kit::kBlack),
        kName, "its trough light gray inside its slot, as NeXTSTEP fills a disabled bar, with no checker");
}

void TestScroller() {
  Screen top{kit::kLight};
  prvsly::nextstep::DrawScroller(top.canvas, kScroller, {.content = kContent});
  const Rect view = prvsly::nextstep::ScrollerContent(kScroller);
  Check(view.left == 31 && view.top == 82 && view.width == 208 && view.height == 117, kName,
        "the view is right of the bar, after the edge's inner line, 117 tall as WebKit lays it out");
  Check(top.At(10, 80) == Color565(kit::kDark) && top.At(11, 81) == Color565(kit::kBlack) &&
            Column(top, 30, 82, 199, Color565(kit::kBlack)) && top.At(12, 82) == Color565(kit::kLight),
        kName, "the scroller is sunken, its inner line in sight, and the bar in its light line ends in the frame line against the view");
  Check(top.At(20, 83) == Color565(kit::kWhite) && top.At(20, 82) != Color565(kit::kWhite) && top.At(27, 129) == Color565(kit::kBlack) &&
            top.At(27, 130) != Color565(kit::kBlack) && top.Holds(kit::kDimple, {.column = 18, .row = 104}),
        kName, "the knob is 47.375 of the 81 of trough, 16 across, and its dimple where WebKit draws it");
  Check(top.Holds(kit::kArrowUp, {.column = 17, .row = 169}) && top.Holds(kit::kArrowDown, {.column = 17, .row = 186}) &&
            top.At(20, 164) == Color565(kit::kLight) && top.At(20, 181) == Color565(kit::kLight) && top.At(20, 198) == Color565(kit::kLight),
        kName, "both arrows stand at the foot, centered as WebKit centers them, a light line above, between and below them");
  Check(top.At(13, 150) == Color565(kit::kDark) && top.At(14, 150) == Color565(kit::kLight) && top.At(13, 151) == Color565(kit::kLight),
        kName, "the trough's checker is dark where its column and row from the trough's corner add up odd");

  Screen scrolled{kit::kLight};
  prvsly::nextstep::DrawScroller(scrolled.canvas, kScroller, {.content = kContent, .scrolled = 25});
  Check(scrolled.At(20, 93) == Color565(kit::kWhite) && scrolled.At(20, 92) != Color565(kit::kWhite) &&
            scrolled.At(27, 140) == Color565(kit::kBlack) && scrolled.Holds(kit::kDimple, {.column = 18, .row = 114}),
        kName, "scrolled by 25, the knob stands at 93 to 140, WebKit's 93.125 and 47.375 put on pixels");

  Screen idle{kit::kLight};
  prvsly::nextstep::DrawScroller(idle.canvas, kScroller, {.content = 20});
  const Ink face = idle.InkIn({.left = 13, .top = 83, .width = 16, .height = 115}, Color565(kit::kLight), Color565(kit::kDark));
  Check(!face.other, kName, "with nothing to scroll the bar's face is an empty trough, no knob and no arrows");
}

}  // namespace

int main() {
  TestSlider();
  TestDisabledSlider();
  TestScroller();
  return prvsly::test::Finish();
}
