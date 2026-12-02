//
// leds_test.cpp
//
// Tests the kit's lamps (interface/nextstep/leds.hpp): how many of a row a
// share lights, the color of each lamp of a row and of a chart, the top of a
// chart that grows, and the pixels a lit lamp, its glow and the field round it
// are drawn with, against the pixels WebKit draws `nx-leds` and `nx-chart`
// with in docs/f12-mockup/desk.html.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/picture/rgb565.hpp"
#include "core/testing/check.hpp"
#include "interface/nextstep/leds.hpp"
#include "interface/nextstep/test_screen.hpp"

#include "prvsly_kit_meters.hpp"
#include "prvsly_kit_tokens.hpp"

#include <array>
#include <cstdint>
#include <cstdlib>
#include <optional>

namespace {

namespace kit = prvsly::kit;
namespace nextstep = prvsly::nextstep;
using nextstep::Color565;
using nextstep::Lamp;
using nextstep::Rect;
using prvsly::test::Check;

constexpr const char *kName = "nextstep leds";
using Screen = nextstep::testing::TestScreen<40, 40>;
/// A lamp of a row, 4 by 8 as `nx-leds` draws it, well inside the screen.
constexpr Rect kRowLamp{.left = 10, .top = 10, .width = 4, .height = 8};
/// How far a channel of an RGB565 pixel may lie from the WebKit's 8 bits:
/// red and blue keep 5 bits, so a step is 8.
constexpr int kChannelStep = 8;
/// WebKit's pixel beside the middle of a lit red lamp's right edge, read from
/// the mockup's screenshot.
constexpr std::uint32_t kHotGlowBeside = 0x490F0DU;
/// The pixel a further column out.
constexpr std::uint32_t kHotGlowFurther = 0x120303U;
/// WebKit's pixel diagonally off a lit red lamp's bottom right corner.
constexpr std::uint32_t kHotGlowCorner = 0x180504U;
/// WebKit's core of a row's second green lamp, `--along` 0.077.
constexpr std::uint32_t kSecondGreen = 0x1E8233U;
/// The load chart's scale on four cores, as activity.js sets it: the top at
/// the cores' count, warm from `LOAD_WARM_SHARE` of them, hot above them all.
constexpr double kCores = 4.0;
/// A row's share that lights every lamp of it.
constexpr double kFull = 1.0;
/// A row's share that lights the first half of it.
constexpr double kHalf = 0.5;

/**
 * @brief Whether an RGB565 pixel is a WebKit color, to a step of its channels.
 * @param pixel The pixel.
 * @param rgb WebKit's color, `0xRRGGBB`.
 * @return `true` if each channel lies within a step.
 */
bool Near(std::uint16_t pixel, std::uint32_t rgb) {
  const std::uint32_t argb = av::Rgb565ToArgb(pixel);
  for (const unsigned shift : {nextstep::kRedShift, nextstep::kGreenShift, 0U}) {
    const int drawn = static_cast<int>((argb >> shift) & nextstep::kChannelMask);
    const int wanted = static_cast<int>((rgb >> shift) & nextstep::kChannelMask);
    if (std::abs(drawn - wanted) > kChannelStep) {
      return false;
    }
  }
  return true;
}

void TestLitLamps() {
  Check(nextstep::LitLamps(0.5, kit::kLedsInARow) == 10, kName, "half a row of twenty lights ten");
  Check(nextstep::LitLamps(0.025, kit::kLedsInARow) == 1 && nextstep::LitLamps(0.024, kit::kLedsInARow) == 0, kName,
        "the first lamp lights at two and a half per cent, rounded as Math.round does");
  Check(nextstep::LitLamps(1.5, kit::kLedsInARow) == kit::kLedsInARow && nextstep::LitLamps(-1.0, kit::kLedsInARow) == 0, kName,
        "a share past either end lights all or none");
}

void TestRowColors() {
  const auto lamp = [](int place) { return nextstep::RowLamp(place, kit::kLedsInARow, kFull); };
  Check(lamp(0).lit && lamp(0).core == kit::kLampLiveStart && lamp(0).glow == kit::kLampLiveStart, kName,
        "the first lamp is the darker green and glows in it");
  Check(Near(Color565(lamp(1).core), kSecondGreen), kName, "the second is as WebKit mixes its green");
  Check(lamp(13).core == kit::kLampLive, kName, "the last green one, the fourteenth, is the paler green");
  Check(lamp(14).core == kit::kLampWarm && lamp(14).glow == kit::kWarm && lamp(17).core == kit::kLampWarm, kName,
        "the fifteenth to the eighteenth are orange, glowing in the kit's warm");
  Check(lamp(18).core == kit::kLampHot && lamp(18).glow == kit::kHot && lamp(19).core == kit::kLampHot, kName,
        "the last two are red, glowing in the kit's hot");
  const Lamp dark = nextstep::RowLamp(14, kit::kLedsInARow, kHalf);
  Check(!dark.lit && dark.core == kit::kLampDark, kName, "a lamp past those lit is dark, whatever its place");
  Check(nextstep::RowLamp(9, kit::kLedsInARow, kHalf).lit && !nextstep::RowLamp(10, kit::kLedsInARow, kHalf).lit, kName,
        "half a row lights its first ten lamps");
}

void TestChart() {
  const std::array<std::optional<double>, 4> low{std::nullopt, 0.4, 3.8, 1.0};
  const std::array<std::optional<double>, 2> high{5.2, 1.0};
  Check(nextstep::ChartTop(low, kCores) == kCores, kName, "a chart's top is its floor while every reading is below it");
  Check(nextstep::ChartTop(high, kCores) == 6.0, kName, "and the highest reading rounded up above it");
  const nextstep::ChartScale scale{.top = kCores, .warm = kCores * kit::kLoadWarmShare, .hot = kCores};
  const auto lamp = [&scale](int place, std::optional<double> value) { return nextstep::ChartLamp(place, kit::kChartLamps, value, scale); };
  Check(lamp(4, 2.0).lit && !lamp(5, 2.0).lit, kName, "half the top lights five of nine lamps, rounded as Math.round does");
  Check(!lamp(0, std::nullopt).lit && !lamp(0, 0.0).lit, kName, "no reading and none at all light nothing");
  Check(lamp(8, kCores).core == kit::kLampWarm && lamp(6, kCores).core == kit::kLampWarm, kName,
        "a lamp standing above the warm share and not above the top is orange");
  Check(lamp(0, kCores).core == nextstep::GreenAlong(kCores / kit::kChartLamps / scale.warm), kName,
        "a green lamp is as far along the green as it stands of the warm share");
  const nextstep::ChartScale grown{.top = 6.0, .warm = scale.warm, .hot = scale.hot};
  Check(nextstep::ChartLamp(8, kit::kChartLamps, 6.0, grown).core == kit::kLampHot, kName,
        "on a grown chart a lamp standing above every core is red");
}

void TestDrawing() {
  Screen screen{kit::kBlack};
  nextstep::DrawLamp(screen.canvas, kRowLamp, nextstep::RowLamp(19, kit::kLedsInARow, kFull));
  const int right = kRowLamp.left + kRowLamp.width;
  const int middle = kRowLamp.top + (kRowLamp.height / 2);
  Check(screen.At(kRowLamp.left, kRowLamp.top) == Color565(kit::kLampHot) && screen.At(right - 1, middle) == Color565(kit::kLampHot), kName,
        "a lit lamp's every pixel is its core");
  Check(Near(screen.At(right, middle), kHotGlowBeside) && Near(screen.At(right + 1, middle), kHotGlowFurther), kName,
        "its glow fades over two pixels as WebKit's one-pixel blur does");
  Check(Near(screen.At(right, kRowLamp.top + kRowLamp.height), kHotGlowCorner), kName, "and fades more at its corners");
  Check(screen.At(right + 2, middle) == Color565(kit::kBlack), kName, "and reaches no further");

  Screen dark{kit::kBlack};
  nextstep::DrawLamp(dark.canvas, kRowLamp, nextstep::RowLamp(0, kit::kLedsInARow, 0.0));
  Check(dark.At(kRowLamp.left, kRowLamp.top) == Color565(kit::kLampDark) && dark.At(right, middle) == Color565(kit::kBlack), kName,
        "a dark lamp has no glow");
}

void TestField() {
  Screen screen{kit::kLight};
  const Rect field{.left = 5, .top = 5, .width = 30, .height = kit::kLampsHeight};
  nextstep::DrawLampField(screen.canvas, field);
  Check(screen.At(field.left, field.top) == Color565(kit::kDark) && screen.At(field.left + field.width - 1, field.top + field.height - 1) ==
                                                                         Color565(kit::kWhite),
        kName, "the field is sunken, dark gray at its top left and white at its bottom right");
  Check(screen.At(field.left + (field.width / 2), field.top + (field.height / 2)) == Color565(kit::kBlack), kName, "and black inside");
}

}  // namespace

int main() {
  TestLitLamps();
  TestRowColors();
  TestChart();
  TestDrawing();
  TestField();
  return prvsly::test::Finish();
}
