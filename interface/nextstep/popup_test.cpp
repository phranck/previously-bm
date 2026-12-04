//
// popup_test.cpp
//
// Tests a pop-up list of the kit (interface/nextstep/popup.hpp) against how
// WebKit draws `nx-popup` with the kit and TeX Gyre Heros (Playwright 1.64.1,
// the F12 mockup's Network panel, Berlin chosen): the button's mark and its
// shadow pixel for pixel, the label's rows, a disabled button's gray label, a
// label cut before the mark, where the list stands over the button and inside
// the room it is shown in, how wide it is, the row lit, and the row a pixel
// lies in.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "interface/nextstep/menu.hpp"
#include "interface/nextstep/popup.hpp"
#include "interface/nextstep/test_screen.hpp"

#include "prvsly_kit_tokens.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace {

namespace kit = prvsly::kit;
using prvsly::nextstep::Color565;
using prvsly::nextstep::DrawPopUpButton;
using prvsly::nextstep::DrawPopUpList;
using prvsly::nextstep::PopUpListRect;
using prvsly::nextstep::PopUpRowAt;
using prvsly::nextstep::Rect;
using prvsly::test::Check;

constexpr const char *kName = "nextstep popup";
constexpr int kWidth = 160;   ///< The test screen's columns.
constexpr int kHeight = 40;   ///< Its rows.
/// The rows of the screen a list of three rows is drawn on: `80`.
constexpr int kListScreenHeight = 80;
/// The button as WebKit lays it out in the mockup, at `147,510`, moved to
/// `kLeft,kTop` on the test screen: `131` by `25`, as wide as its widest city.
constexpr int kLeft = 7;
constexpr int kTop = 5;         ///< As `kLeft`.
constexpr int kButtonWidth = 131;
constexpr int kButtonHeight = 25;  ///< As `kButtonWidth`.
constexpr Rect kButton{.left = kLeft, .top = kTop, .width = kButtonWidth, .height = kButtonHeight};
/// The mockup's button's place, where the list's numbers are measured.
constexpr Rect kMockupButton{.left = 147, .top = 510, .width = kButtonWidth, .height = kButtonHeight};
/// The mockup's desk: `800` by `600`.
constexpr Rect kDesk{.left = 0, .top = 0, .width = 800, .height = 600};
/// The first of the mark's rows and columns below as WebKit draws them, from
/// the button's top left: rows `516` to `527` and columns `250` to `263` of
/// the mockup.
constexpr int kMarkRowsFrom = 6;
constexpr int kMarkColumnsFrom = 103;
/// Those pixels from the top, `W` white, `L` the light face, `D` dark gray,
/// `K` black: the raised box's white top and left, its dark gray and black
/// bottom and right, and its shadow two pixels right and down.
constexpr std::array<std::string_view, 12> kMarkRows{
    "LLLLLLLLLLLLLL", "LLLLLLLLLLLLLL", "LLWWWWWWWWKLLL", "LLWLLLLLLDKLLL", "LLWLLLLLLDKDDL", "LLWLLLLLLDKDDL",
    "LLWDDDDDDDKDDL", "LLKKKKKKKKKDDL", "LLLLDDDDDDDDDL", "LLLLDDDDDDDDDL", "LLLLLLLLLLLLLL", "LLLLLLLLLLLLLL"};
/// The rows "Berlin" is inked on below the button's top, and its first
/// column right of the button's left, as WebKit sets it: `8` to `17`, and
/// `16`.
constexpr int kLabelInkTop = 8;
constexpr int kLabelInkBottom = 17;
constexpr int kLabelInkLeft = 16;
/// The zones' rows the list offers: `29`, each `kit::kRow` tall.
constexpr std::size_t kZones = 29;
/// Berlin's row among them.
constexpr std::size_t kBerlin = 13;
/// Where WebKit puts Berlin's list in the mockup: at the button's left, held
/// `20` pixels from the desk's top so its `kZones` rows end at the desk's
/// bottom.
constexpr int kHeldTop = 20;
constexpr int kListHeight = static_cast<int>(kZones) * kit::kRow;  ///< As `kHeldTop`: `580`.
/// A room tall enough to hold the list where it stands over the button: a
/// display of `1920` by `1080`.
constexpr Rect kTallRoom{.left = 0, .top = 0, .width = 1920, .height = 1080};
/// Where the list stands there: the button's top, half the button's height
/// less a row's, less Berlin's rows above it, `252.5`, on a whole pixel.
constexpr int kFreeTop = 253;
/// A button near the desk's right end, its list moved in, standing where
/// half the button's height less a row's puts it, `2.5` down, on a whole
/// pixel.
constexpr Rect kRightButton{.left = 750, .top = 100, .width = kButtonWidth, .height = kButtonHeight};
constexpr int kRightTop = 103;  ///< As `kRightButton`.

/** @brief A screen of the light face with one pop-up button on it. */
struct Screen : prvsly::nextstep::testing::TestScreen<kWidth, kHeight> {
  /**
   * @brief A screen with a button drawn at `kButton`.
   * @param label Its label.
   * @param disabled Whether it is disabled.
   */
  explicit Screen(std::string_view label, bool disabled = false) : TestScreen(kit::kLight) {
    DrawPopUpButton(canvas, kButton, {.label = label, .disabled = disabled});
  }

  /**
   * @brief One row's pixels, as letters.
   * @param row The row.
   * @param from The first column.
   * @param count How many columns.
   * @return `W`, `L`, `D` or `K` for each, `?` for any other color.
   */
  [[nodiscard]] std::string Letters(int row, int from, int count) const {
    std::string letters;
    for (int column = from; column < from + count; ++column) {
      const std::uint16_t pixel = At(column, row);
      letters += pixel == Color565(kit::kWhite)   ? 'W'
                 : pixel == Color565(kit::kLight) ? 'L'
                 : pixel == Color565(kit::kDark)  ? 'D'
                 : pixel == Color565(kit::kBlack) ? 'K'
                                                  : '?';
    }
    return letters;
  }
};

/// The rows of the raised edge at a button's bottom, its dark gray and its
/// black, as WebKit draws it: `2`.
constexpr int kBottomEdgeRows = 2;

/**
 * @brief The label's room on the test screen: the button's face inside its
 *        raised edge, from its left to the mark.
 * @return The rectangle.
 */
Rect LabelArea() {
  return {.left = kLeft + kit::kEdgeBorder,
          .top = kTop + kit::kEdgeBorder,
          .width = kMarkColumnsFrom,
          .height = kButtonHeight - kit::kEdgeBorder - kBottomEdgeRows};
}

void TestMark() {
  const Screen screen("Berlin");
  bool same = true;
  for (std::size_t row = 0; row < kMarkRows.size(); ++row) {
    same = same && screen.Letters(kTop + kMarkRowsFrom + static_cast<int>(row), kLeft + kMarkColumnsFrom,
                                  static_cast<int>(kMarkRows.at(row).size())) == kMarkRows.at(row);
  }
  Check(same, kName, "the mark and its shadow lie where WebKit draws them, pixel for pixel");
}

void TestLabel() {
  const Screen screen("Berlin");
  const prvsly::nextstep::testing::Ink ink = screen.InkIn(LabelArea(), Color565(kit::kLight), Color565(kit::kBlack));
  Check(ink.top == kTop + kLabelInkTop && ink.bottom == kTop + kLabelInkBottom, kName, "the label is inked on WebKit's rows");
  Check(ink.left >= kLeft + kLabelInkLeft - 1 && ink.left <= kLeft + kLabelInkLeft + 1, kName,
        "and starts within a column of where WebKit starts it");
  const Screen disabled("Berlin", true);
  const prvsly::nextstep::testing::Ink gray = disabled.InkIn(LabelArea(), Color565(kit::kLight), Color565(kit::kDark));
  Check(gray.top == ink.top && gray.left == ink.left &&
            disabled.Letters(kTop + kLabelInkTop + 2, kLeft + kLabelInkLeft, kMarkColumnsFrom - kLabelInkLeft).find('K') == std::string::npos,
        kName, "a disabled button grays its label, which stays where it was");
  const Screen cut("A city whose name runs far past the mark at the right");
  const prvsly::nextstep::testing::Ink cut_ink = cut.InkIn(LabelArea(), Color565(kit::kLight), Color565(kit::kBlack));
  const int mark_left = kLeft + kButtonWidth - kit::kEdgeBorder - kit::kButtonPadInline - prvsly::nextstep::kPopUpMarkShadow -
                        prvsly::nextstep::kPopUpMarkWidth;
  Check(cut_ink.right < mark_left && cut.Letters(kTop + kMarkRowsFrom + 2, mark_left, prvsly::nextstep::kPopUpMarkWidth) ==
                                         "WWWWWWWWK",
        kName, "a label too long for the button is cut before the mark, which stays whole");
}

void TestListPlace() {
  const std::array<std::string_view, kZones> rows{};
  const std::array<std::string_view, 3> few{"Berlin", "London", "Tokyo"};
  const Rect held = PopUpListRect(kMockupButton, rows, kBerlin, kDesk);
  Check(held.left == kMockupButton.left && held.top == kHeldTop && held.width == kButtonWidth && held.height == kListHeight, kName,
        "Berlin's list in the mockup stands at 147,20, 131 by 580, as WebKit holds it inside the desk");
  const Rect free = PopUpListRect(kMockupButton, rows, kBerlin, kTallRoom);
  Check(free.top == kFreeTop, kName, "in a taller room the chosen row lies over the button, its middle on the button's, half a pixel down");
  const Rect right = PopUpListRect(kRightButton, few, 0, kDesk);
  Check(right.left == kDesk.width - kButtonWidth && right.top == kRightTop, kName, "a list past the room's right end is moved in");
  Check(PopUpListRect(kMockupButton, few, few.size() + 1, kDesk).top == PopUpListRect(kMockupButton, few, few.size() - 1, kDesk).top, kName,
        "a chosen row past the last counts as the last");
  const std::array<std::string_view, 2> wide{"Berlin", "A city whose name runs far past any button's width"};
  const Rect wider = PopUpListRect(kMockupButton, wide, 0, kDesk);
  Check(wider.width > kButtonWidth && wider.width == static_cast<int>(std::lround(prvsly::nextstep::EntryWidth({.text = wide[1]}))),
        kName, "a row wider than the button makes the list as wide as that row's entry");
}

void TestListRows() {
  const std::array<std::string_view, 3> few{"Berlin", "London", "Tokyo"};
  const Rect list{.left = 10, .top = 5, .width = 100, .height = 3 * kit::kRow};
  Check(PopUpRowAt(list, few.size(), {.column = 10, .row = 5}) == std::size_t{0} &&
            PopUpRowAt(list, few.size(), {.column = 109, .row = 5 + kit::kRow}) == std::size_t{1} &&
            PopUpRowAt(list, few.size(), {.column = 50, .row = 5 + (3 * kit::kRow) - 1}) == std::size_t{2},
        kName, "a pixel in a row lies in that row, its first and last pixels included");
  Check(!PopUpRowAt(list, few.size(), {.column = 9, .row = 10}) && !PopUpRowAt(list, few.size(), {.column = 110, .row = 10}) &&
            !PopUpRowAt(list, few.size(), {.column = 50, .row = 4}) && !PopUpRowAt(list, few.size(), {.column = 50, .row = 5 + (3 * kit::kRow)}),
        kName, "one beside, above or below the list in none");
  prvsly::nextstep::testing::TestScreen<kWidth, kListScreenHeight> plain(kit::kLight);
  prvsly::nextstep::testing::TestScreen<kWidth, kListScreenHeight> lit(kit::kLight);
  DrawPopUpList(plain.canvas, list, few, std::nullopt);
  DrawPopUpList(lit.canvas, list, few, std::size_t{1});
  bool only_that_row = true;
  bool differs = false;
  for (int row = 0; row < kListScreenHeight; ++row) {
    for (int column = 0; column < kWidth; ++column) {
      const bool other = plain.At(column, row) != lit.At(column, row);
      const bool in_row = column >= list.left && column < list.left + list.width && row >= list.top + kit::kRow &&
                          row < list.top + (2 * kit::kRow);
      differs = differs || other;
      only_that_row = only_that_row && (!other || in_row);
    }
  }
  Check(differs && only_that_row, kName, "the lit row is drawn otherwise, and nothing else is");
}

}  // namespace

int main() {
  TestMark();
  TestLabel();
  TestListPlace();
  TestListRows();
  return prvsly::test::Finish();
}
