//
// nextstep_test.cpp
//
// Tests drawing in Previously's NeXTSTEP look (interface/nextstep/): a
// canvas keeps every write inside its picture, also seen from another
// corner, and refuses a shape its buffer can't hold, the kit's four edges are laid round a box pixel
// for pixel as the admin lays their pictures, the corners and the clear
// pixels included, and none round a box too small for them, and a
// paragraph wraps between its words as a browser wraps it.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "interface/nextstep/canvas.hpp"
#include "interface/nextstep/edges.hpp"
#include "interface/nextstep/text.hpp"

#include "prvsly_kit_tokens.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

namespace {

using prvsly::nextstep::Canvas;
using prvsly::nextstep::Color565;
using prvsly::nextstep::DrawEdge;
using prvsly::nextstep::Edge;
using prvsly::test::Check;

constexpr const char *kName = "nextstep drawing";
constexpr int kWidth = 10;   ///< The test picture's columns.
constexpr int kHeight = 8;   ///< Its rows.
/// A capital's rows at the kit's 12 px: `9`, as `design/kit/base.css`
/// measured NeXTSTEP's own off the running system.
constexpr int kCapitalRows = 9;

/** @brief A test picture of `kWidth` by `kHeight`, all the kit's light gray. */
struct Picture {
  std::array<std::uint16_t, static_cast<std::size_t>(kWidth) * kHeight> pixels{};  ///< Its pixels.
  Canvas canvas{pixels, {.width = kWidth, .height = kHeight, .pitch = kWidth}};  ///< A canvas over them.

  Picture() { std::ranges::fill(pixels, Color565(prvsly::kit::kLight)); }

  /**
   * @brief One pixel.
   * @param column Its column.
   * @param row Its row.
   * @return It, RGB565.
   */
  [[nodiscard]] std::uint16_t At(int column, int row) const {
    return pixels.at((static_cast<std::size_t>(row) * kWidth) + static_cast<std::size_t>(column));
  }
};

const std::uint16_t kWhite = Color565(prvsly::kit::kWhite);
const std::uint16_t kLight = Color565(prvsly::kit::kLight);
const std::uint16_t kDark = Color565(prvsly::kit::kDark);
const std::uint16_t kBlack = Color565(prvsly::kit::kBlack);

void TestCanvas() {
  Picture picture;
  picture.canvas.Set({.column = 2, .row = 3}, kBlack);
  picture.canvas.Set({.column = -1, .row = 0}, kBlack);
  picture.canvas.Set({.column = kWidth, .row = 0}, kBlack);
  Check(picture.At(2, 3) == kBlack && std::ranges::count(picture.pixels, kBlack) == 1, kName,
        "a pixel inside is set, and none outside");
  picture.canvas.Fill({.left = -2, .top = kHeight - 2, .width = 4, .height = 9}, kWhite);
  Check(std::ranges::count(picture.pixels, kWhite) == 4 && picture.At(0, kHeight - 1) == kWhite &&
            picture.At(1, kHeight - 2) == kWhite,
        kName, "a rectangle reaching past two sides fills only what is inside");
  std::array<std::uint16_t, 4> few{};
  Canvas small{few, {.width = 3, .height = 2, .pitch = 3}};
  Check(small.Width() == 0 && small.Height() == 0, kName, "a shape the buffer can't hold is an empty canvas");
}

void TestShifted() {
  Picture picture;
  Canvas moved = picture.canvas.Shifted({.column = 3, .row = 2});
  moved.Set({.column = 0, .row = 0}, kBlack);
  moved.Fill({.left = 5, .top = 4, .width = 9, .height = 9}, kWhite);
  Check(moved.Width() == kWidth - 3 && moved.Height() == kHeight - 2 && picture.At(3, 2) == kBlack, kName,
        "a shifted canvas draws its 0, 0 at the corner it was shifted to");
  Check(std::ranges::count(picture.pixels, kWhite) == 4 && picture.At(8, 6) == kWhite && picture.At(9, 7) == kWhite, kName,
        "and keeps its writes inside the picture, cut at its right and bottom");
  Canvas clipped = picture.canvas.Clipped({.left = 4, .top = 0, .width = 2, .height = kHeight}).Shifted({.column = 3, .row = 0});
  clipped.Fill({.left = -3, .top = 0, .width = kWidth, .height = 1}, kDark);
  Check(std::ranges::count(picture.pixels, kDark) == 2 && picture.At(4, 0) == kDark && picture.At(5, 0) == kDark, kName,
        "a clip stays where it was in the picture");
  Picture back;
  Canvas up_left = back.canvas.Shifted({.column = -2, .row = -1});
  up_left.Fill({.left = 0, .top = 0, .width = 4, .height = 3}, kWhite);
  up_left.Set({.column = 3, .row = 2}, kBlack);
  up_left.Set({.column = 1, .row = 0}, kBlack);
  Check(up_left.Width() == kWidth + 2 && up_left.Height() == kHeight + 1 && back.At(1, 1) == kBlack &&
            std::ranges::count(back.pixels, kBlack) == 1 && std::ranges::count(back.pixels, kWhite) == 3,
        kName, "a corner left of and above the picture draws everything moved left and up, cut at its left and top");
  Picture beyond;
  Canvas past = beyond.canvas.Shifted({.column = kWidth, .row = 0});
  past.Fill({.left = -kWidth, .top = 0, .width = kWidth, .height = kHeight}, kBlack);
  Check(past.Width() == 0 && std::ranges::count(beyond.pixels, kBlack) == static_cast<long>(beyond.pixels.size()), kName,
        "a corner past the picture's right edge draws only what comes back into it");
  std::array<std::uint16_t, (2 * kWidth) + 3> rows{};
  Canvas tight{rows, {.width = 3, .height = 3, .pitch = kWidth}};
  Check(tight.Width() == 3, kName, "a buffer that ends with its last row's pixels holds the shape");
}

void TestRaised() {
  Picture picture;
  DrawEdge(picture.canvas, {.left = 1, .top = 1, .width = 8, .height = 6}, Edge::Raised);
  Check(picture.At(1, 1) == kWhite && picture.At(1, 5) == kWhite && picture.At(7, 1) == kWhite, kName,
        "raised: white on the top and the left, the top left corner included");
  Check(picture.At(8, 1) == kBlack && picture.At(8, 6) == kBlack && picture.At(4, 6) == kBlack && picture.At(1, 6) == kBlack, kName,
        "raised: black outside on the right and the bottom, which runs to the bottom left corner as NeXTSTEP's does");
  Check(picture.At(7, 2) == kDark && picture.At(4, 5) == kDark, kName, "raised: dark gray inside on the right and the bottom");
  Check(picture.At(2, 2) == kLight && picture.At(4, 3) == kLight && picture.At(0, 0) == kLight, kName,
        "raised: the clear corner, the inside and what is outside the box keep their gray");
}

void TestSunkenAndGroove() {
  Picture sunken;
  DrawEdge(sunken.canvas, {.left = 0, .top = 0, .width = kWidth, .height = kHeight}, Edge::Sunken);
  Check(sunken.At(0, 0) == kDark && sunken.At(1, 1) == kBlack && sunken.At(kWidth - 1, 0) == kWhite &&
            sunken.At(1, kHeight - 1) == kWhite && sunken.At(2, 2) == kLight,
        kName, "sunken: dark gray outside and black inside on the top and left, white below and right");
  Picture groove;
  DrawEdge(groove.canvas, {.left = 0, .top = 0, .width = kWidth, .height = kHeight}, Edge::Groove);
  Check(groove.At(0, 0) == kDark && groove.At(1, 1) == kWhite && groove.At(kWidth - 2, kHeight - 2) == kDark &&
            groove.At(kWidth - 1, 1) == kWhite,
        kName, "groove: dark gray then white on the top and left, white then dark gray below and right");
}


void TestSlot() {
  Picture slot;
  DrawEdge(slot.canvas, {.left = 0, .top = 0, .width = kWidth, .height = kHeight}, Edge::Slot);
  Check(slot.At(0, 0) == kBlack && slot.At(kWidth - 1, 0) == kBlack && slot.At(0, kHeight - 1) == kBlack &&
            slot.At(0, 2) == kBlack,
        kName, "slot: black on the top and the left, the top right and bottom left corners included");
  Check(slot.At(kWidth - 1, 1) == kWhite && slot.At(kWidth - 1, kHeight - 1) == kWhite && slot.At(2, kHeight - 1) == kWhite,
        kName, "slot: white on the right and the bottom");
  Check(slot.At(1, 1) == kLight && slot.At(kWidth - 2, kHeight - 2) == kLight && slot.At(2, 2) == kLight, kName,
        "slot: one line, and the box keeps its own gray inside it");
}

void TestTooSmall() {
  Picture picture;
  DrawEdge(picture.canvas, {.left = 0, .top = 0, .width = prvsly::nextstep::kEdgeBoxMin - 1, .height = kHeight}, Edge::Raised);
  Check(std::ranges::count(picture.pixels, kLight) == static_cast<long>(picture.pixels.size()), kName,
        "a box too narrow for both sides' lines gets no edge");
}

}  // namespace

/** @brief A white picture to set text on, `kTextWidth` by `kTextHeight`. */
struct Page {
  static constexpr int kTextWidth = 48;   ///< Its columns.
  static constexpr int kTextHeight = 32;  ///< Its rows.
  static constexpr int kBaseline = 24;    ///< The row the text stands on.
  std::array<std::uint16_t, static_cast<std::size_t>(kTextWidth) * kTextHeight> pixels{};  ///< Its pixels.
  Canvas canvas{pixels, {.width = kTextWidth, .height = kTextHeight, .pitch = kTextWidth}};  ///< A canvas over them.

  Page() { std::ranges::fill(pixels, Color565(prvsly::kit::kWhite)); }

  /**
   * @brief The rows that hold ink.
   * @return Their number: rows with a pixel that isn't white.
   */
  [[nodiscard]] int InkRows() const {
    int rows = 0;
    for (int row = 0; row < kTextHeight; ++row) {
      const auto line = std::span{pixels}.subspan(static_cast<std::size_t>(row) * kTextWidth, kTextWidth);
      rows += std::ranges::any_of(line, [](std::uint16_t pixel) { return pixel != Color565(prvsly::kit::kWhite); }) ? 1 : 0;
    }
    return rows;
  }

  /**
   * @brief The first row that holds ink.
   * @return It, or `kTextHeight` without ink.
   */
  [[nodiscard]] int TopInkRow() const {
    for (int row = 0; row < kTextHeight; ++row) {
      const auto line = std::span{pixels}.subspan(static_cast<std::size_t>(row) * kTextWidth, kTextWidth);
      if (std::ranges::any_of(line, [](std::uint16_t pixel) { return pixel != Color565(prvsly::kit::kWhite); })) {
        return row;
      }
    }
    return kTextHeight;
  }

  /**
   * @brief How much ink there is: the darkness of every pixel added up.
   * @return The sum of each pixel's distance from white in its green.
   */
  [[nodiscard]] long Ink() const {
    long ink = 0;
    for (const std::uint16_t pixel : pixels) {
      ink += static_cast<long>(av::rgb565::kGreenMax - ((pixel >> av::rgb565::kGreenShift) & av::rgb565::kGreenMax));
    }
    return ink;
  }
};

void TestText() {
  using prvsly::nextstep::DrawText;
  using prvsly::nextstep::TextStyle;
  using prvsly::nextstep::TextWidth;
  using prvsly::nextstep::Weight;
  const TextStyle regular{.weight = Weight::Regular, .size = prvsly::kit::kTextSize, .color = prvsly::kit::kBlack};
  const TextStyle bold{.weight = Weight::Bold, .size = prvsly::kit::kTextSize, .color = prvsly::kit::kBlack};

  Page capital;
  const float width = DrawText(capital.canvas, {.column = 2, .row = Page::kBaseline}, "H", regular);
  Check(capital.InkRows() == kCapitalRows && capital.TopInkRow() == Page::kBaseline - kCapitalRows, kName,
        "a capital at the kit's 12 px is 9 rows tall, standing on its baseline, as the kit measured NeXTSTEP's");
  Check(width == TextWidth("H", regular) && width > 0, kName, "the width drawn is the width measured");

  Page heavy;
  DrawText(heavy.canvas, {.column = 2, .row = Page::kBaseline}, "H", bold);
  Check(heavy.Ink() > capital.Ink(), kName, "bold puts down more ink than regular");

  Check(TextWidth("AV", regular) < TextWidth("A", regular) + TextWidth("V", regular), kName,
        "a pair the face kerns stands closer than its letters alone");

  Page plain;
  Page umlaut;
  DrawText(plain.canvas, {.column = 2, .row = Page::kBaseline}, "A", regular);
  DrawText(umlaut.canvas, {.column = 2, .row = Page::kBaseline}, "\xC3\x84", regular);
  Check(umlaut.TopInkRow() < plain.TopInkRow(), kName, "an umlaut, read from UTF-8, puts its dots above the letter");
}

/** @brief A line WebKit set in the kit's face, and the row its capitals stood on. */
struct MeasuredLine {
  prvsly::nextstep::Weight weight;  ///< The weight.
  int size;                         ///< The size in pixels to the em.
  float top;                        ///< The line's top, to a fraction.
  int height;                       ///< Its `line-height`.
  int baseline;                     ///< The row under the capitals' ink.
};

void TestBaseline() {
  using prvsly::nextstep::BaselineRow;
  using prvsly::nextstep::Weight;
  // Read off headless WebKit 2370 (Playwright 1.64.1) drawing the kit with
  // TeX Gyre Heros: a window's title, a menu's title and entry, a shortcut,
  // and lines a quarter and three quarters of a row down.
  constexpr std::array<MeasuredLine, 7> kMeasured{{
      {.weight = Weight::Bold, .size = 12, .top = 13.5F, .height = 16, .baseline = 26},
      {.weight = Weight::Bold, .size = 12, .top = 11.0F, .height = 20, .baseline = 26},
      {.weight = Weight::Regular, .size = 12, .top = 33.5F, .height = 16, .baseline = 47},
      {.weight = Weight::Regular, .size = 11, .top = 33.5F, .height = 16, .baseline = 46},
      {.weight = Weight::Bold, .size = 12, .top = 1030.75F, .height = 16, .baseline = 1044},
      {.weight = Weight::Regular, .size = 13, .top = 1156.0F, .height = 16, .baseline = 1170},
      {.weight = Weight::Regular, .size = 10, .top = 26.25F, .height = 16, .baseline = 39},
  }};
  const bool all = std::ranges::all_of(kMeasured, [](const MeasuredLine &line) {
    return BaselineRow({.top = line.top, .height = line.height}, {.weight = line.weight, .size = line.size}) == line.baseline;
  });
  Check(all, kName, "a line's baseline falls on the row WebKit sets it on");
}

void TestWrap() {
  using prvsly::nextstep::TextWidth;
  using prvsly::nextstep::WrapParagraph;
  const prvsly::nextstep::TextStyle style{};
  const float room = TextWidth("ab cd", style);
  std::array<std::string_view, 3> lines{};
  Check(WrapParagraph("ab cd ef", style, room, lines) == 2 && lines[0] == "ab cd" && lines[1] == "ef", kName,
        "a paragraph wraps after the most words that fit, the space between the lines left out");
  Check(WrapParagraph("abcdefghijklmnop q", style, room, lines) == 2 && lines[0] == "abcdefghijklmnop" && lines[1] == "q", kName,
        "a word wider than the room stands on a line of its own");
  Check(WrapParagraph("", style, room, lines) == 0, kName, "an empty paragraph has no lines");
  std::array<std::string_view, 1> one{};
  Check(WrapParagraph("ab cd ef gh ij", style, room, one) == 3 && one[0] == "ab cd", kName,
        "every line is counted, and as many written as there is room for");
}

void TestBlend() {
  Picture picture;
  picture.canvas.Blend({.column = 0, .row = 0}, {.color = kBlack, .coverage = 0});
  picture.canvas.Blend({.column = 1, .row = 0}, {.color = kBlack, .coverage = prvsly::nextstep::kFullCoverage});
  picture.canvas.Blend({.column = 2, .row = 0}, {.color = kWhite, .coverage = prvsly::nextstep::kFullCoverage / 2});
  const std::uint16_t between = picture.At(2, 0);
  Check(picture.At(0, 0) == kLight && picture.At(1, 0) == kBlack, kName, "no coverage leaves a pixel, full coverage sets it");
  Check(between != kLight && between != kWhite, kName, "half coverage lies between the two");
}

int main() {
  TestCanvas();
  TestShifted();
  TestRaised();
  TestSunkenAndGroove();
  TestSlot();
  TestTooSmall();
  TestBlend();
  TestText();
  TestBaseline();
  TestWrap();
  return prvsly::test::Finish();
}
