//
// browser_test.cpp
//
// Tests the kit's browser (interface/nextstep/browser.hpp) against how WebKit
// draws `nx-scroller.browser` with the kit (Playwright 1.64.1), 400 by 168 at
// 20, 20: where the columns, their titles, lists and arrows stand, the strip
// along the foot with its knob and arrows for three columns scrolled to the
// last two, and an empty strip for two.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "interface/nextstep/browser.hpp"
#include "interface/nextstep/test_screen.hpp"

#include "prvsly_kit_pictures.hpp"
#include "prvsly_kit_tokens.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <string_view>
#include <utility>

namespace {

namespace kit = prvsly::kit;
using prvsly::nextstep::BrowserColumn;
using prvsly::nextstep::Color565;
using prvsly::nextstep::Rect;
using prvsly::nextstep::testing::Ink;
using prvsly::test::Check;

constexpr const char *kName = "nextstep browser";
using Screen = prvsly::nextstep::testing::TestScreen<500, 220>;
/// The browser, where the WebKit page puts it.
constexpr Rect kBox{.left = 20, .top = 20, .width = 400, .height = 168};
/// The card's root, its disks folder and a folder in it, as the mockup has them.
constexpr std::array<std::string_view, 2> kRoot{"disks", "roms"};
constexpr std::array<bool, 2> kRootFolders{true, true};  ///< As `kRoot`.
constexpr std::array<std::string_view, 5> kDisks{"nextstep", "openstep", "blank660.sd", "developer-3.3.iso", "nextstep-3.3.img"};
constexpr std::array<bool, 5> kDisksFolders{true, true, false, false, false};  ///< As `kDisks`.
constexpr std::array<std::string_view, 2> kNextstep{"nextstep-3.0.img", "nextstep-3.3.img"};

/**
 * @brief Whether every point holds its color.
 * @param screen The screen.
 * @param points Each point's column, row and color.
 * @return `true` if all do.
 */
template <std::size_t Count>
bool Holds(const Screen &screen, const std::array<std::pair<std::pair<int, int>, std::uint32_t>, Count> &points) {
  bool all = true;
  for (const auto &[at, color] : points) {
    all = all && screen.At(at.first, at.second) == Color565(color);
  }
  return all;
}

void TestPlaces() {
  const prvsly::nextstep::BrowserColumnBoxes left = prvsly::nextstep::BrowserColumnAt(kBox, 0);
  const prvsly::nextstep::BrowserColumnBoxes right = prvsly::nextstep::BrowserColumnAt(kBox, 1);
  Check(left.title.left == 20 && left.title.width == 198 && left.title.height == 20 && right.title.left == 222 &&
            left.list.top == 42 && left.list.height == 123,
        kName, "two columns 198 wide and 4 apart, a title 20 tall and 2 above its list, as WebKit lays them out");
  const Rect strip = prvsly::nextstep::BrowserStrip(kBox);
  Check(strip.top == 167 && strip.height == 21 && strip.width == 400, kName, "the strip along the foot is 21 tall");
}

void TestThreeColumns() {
  Screen screen{kit::kLight};
  const std::array<BrowserColumn, 3> columns{{{.title = "/", .rows = kRoot, .folders = kRootFolders, .chosen = 0},
                                              {.title = "disks", .rows = kDisks, .folders = kDisksFolders, .chosen = 0},
                                              {.title = "nextstep", .rows = kNextstep, .chosen = 1}}};
  prvsly::nextstep::DrawBrowser(screen.canvas, kBox, {.columns = columns, .first = 1});
  constexpr std::array<std::pair<std::pair<int, int>, std::uint32_t>, 11> kTitlesAndLists{{
      {{20, 20}, kit::kDark}, {{21, 21}, kit::kBlack}, {{30, 25}, kit::kDark}, {{216, 38}, kit::kLight}, {{217, 39}, kit::kWhite},
      {{219, 30}, kit::kLight}, {{221, 30}, kit::kLight}, {{20, 42}, kit::kDark}, {{21, 43}, kit::kBlack}, {{40, 60}, kit::kBlack},
      {{217, 164}, kit::kWhite}}};
  Check(Holds(screen, kTitlesAndLists), kName,
        "a title's sunken edge and dark gray, the gap between columns, and a list's sunken edge and bar where WebKit draws them");
  Check(screen.Holds(kit::kBranchChosen, {.column = 205, .row = 48}) && screen.Holds(kit::kBranch, {.column = 205, .row = 63}), kName,
        "a folder's arrow stands 5 from the list's edge in its row's middle, the chosen row's own");
  const Ink words = screen.InkIn({.left = 41, .top = 59, .width = 159, .height = 15}, Color565(kit::kLight), Color565(kit::kBlack));
  // WebKit inks the pixel before a letter's stem and the row above its top
  // faintly where stb_truetype may leave them.
  Check(words.left >= 43 && words.left <= 44 && words.top >= 62 && words.top <= 63 && words.bottom == 73, kName,
        "a row's words stand where WebKit sets them");
  constexpr std::array<std::pair<std::pair<int, int>, std::uint32_t>, 5> kStrip{
      {{{20, 167}, kit::kDark}, {{21, 168}, kit::kBlack}, {{22, 169}, kit::kLight}, {{144, 170}, kit::kWhite}, {{384, 172}, kit::kLight}}};
  Check(Holds(screen, kStrip) && screen.At(143, 172) != Color565(kit::kWhite), kName,
        "the strip's edge and light line, and its knob from 144, WebKit's 144.125, for two of three columns scrolled to the last");
  Check(screen.Holds(kit::kArrowLeft, {.column = 389, .row = 174}) && screen.Holds(kit::kArrowRight, {.column = 406, .row = 174}), kName,
        "its arrows at the strip's right end, as WebKit draws them");
}

void TestTwoColumns() {
  Screen screen{kit::kLight};
  const std::array<BrowserColumn, 2> columns{{{.title = "/", .rows = kRoot, .folders = kRootFolders, .chosen = 0},
                                              {.title = "disks", .rows = kDisks, .folders = kDisksFolders, .chosen = 4}}};
  prvsly::nextstep::DrawBrowser(screen.canvas, kBox, {.columns = columns});
  const Ink face = screen.InkIn({.left = 23, .top = 170, .width = 395, .height = 16}, Color565(kit::kLight), Color565(kit::kDark));
  Check(!face.other, kName, "with every column in view the strip is an empty trough, no knob and no arrows");
}

/// Many rows, so a column scrolls and its scroller has arrows.
constexpr std::array<std::string_view, 20> kMany{"a", "b", "c", "d", "e", "f", "g", "h", "i", "j",
                                                 "k", "l", "m", "n", "o", "p", "q", "r", "s", "t"};

void TestHits() {
  namespace nextstep = prvsly::nextstep;
  const Rect view = nextstep::ScrollerContent(nextstep::BrowserColumnAt(kBox, 1).list);
  const BrowserColumn column{.title = "disks", .rows = kDisks, .folders = kDisksFolders};
  const auto row_at = [&](int offset_column, int offset_row, const BrowserColumn &shown) {
    return nextstep::BrowserRowAt(kBox, 1, shown, {.column = view.left + offset_column, .row = view.top + offset_row});
  };
  Check(row_at(5, 0, column) == 0 && row_at(5, kit::kListRow - 1, column) == 0 && row_at(5, kit::kListRow, column) == 1 &&
            row_at(view.width - 1, (4 * kit::kListRow) + 1, column) == 4,
        kName, "a pixel in a row's band is that row, the bands kit::kListRow apart from the view's top");
  Check(!row_at(5, 5 * kit::kListRow, column) && !row_at(-3, 0, column) && !row_at(view.width, 0, column) && !row_at(5, -1, column), kName,
        "and none below the last row, on the bar, or outside the view");
  const BrowserColumn scrolled{.title = "disks", .rows = kDisks, .folders = kDisksFolders, .scrolled = 2 * kit::kListRow};
  Check(row_at(5, 0, scrolled) == 2 && row_at(5, kit::kListRow, scrolled) == 3, kName, "a scrolled column's rows move up under the pixels");
  Check(nextstep::BrowserRowsInView(kBox) == 8, kName, "a list of 123 pixels shows 8 whole rows");

  const BrowserColumn many{.title = "disks", .rows = kMany};
  Screen screen{kit::kLight};
  const std::array<BrowserColumn, 2> columns{{{.title = "/", .rows = kRoot, .folders = kRootFolders, .chosen = 0}, many}};
  nextstep::DrawBrowser(screen.canvas, kBox, {.columns = columns});
  nextstep::Point down{};
  nextstep::Point up{};
  for (int row = view.top; row < view.top + view.height; ++row) {
    for (int column_at = view.left - kit::kScroller; column_at < view.left; ++column_at) {
      if (screen.Holds(kit::kArrowDown, {.column = column_at, .row = row})) {
        down = {.column = column_at + 1, .row = row + 1};
      }
      if (screen.Holds(kit::kArrowUp, {.column = column_at, .row = row})) {
        up = {.column = column_at + 1, .row = row + 1};
      }
    }
  }
  Check(down.row != 0 && nextstep::BrowserColumnArrowAt(kBox, 1, many, down) == nextstep::BarArrow::Forward &&
            nextstep::BrowserColumnArrowAt(kBox, 1, many, up) == nextstep::BarArrow::Back &&
            nextstep::BrowserColumnArrowAt(kBox, 1, many, {.column = view.left + 5, .row = view.top + 5}) == nextstep::BarArrow::None &&
            nextstep::BrowserColumnArrowAt(kBox, 1, column, down) == nextstep::BarArrow::None,
        kName, "a column's scroller has its arrows where they are drawn, and none while the rows fit");

  const std::array<BrowserColumn, 3> three{{{.title = "/", .rows = kRoot}, {.title = "disks", .rows = kDisks}, {.title = "nextstep", .rows = kNextstep}}};
  const nextstep::BrowserView path{.columns = three, .first = 1};
  Check(nextstep::BrowserStripArrowAt(kBox, path, {.column = 389, .row = 174}) == nextstep::BarArrow::Back &&
            nextstep::BrowserStripArrowAt(kBox, path, {.column = 406, .row = 174}) == nextstep::BarArrow::Forward &&
            nextstep::BrowserStripArrowAt(kBox, path, {.column = 300, .row = 174}) == nextstep::BarArrow::None &&
            nextstep::BrowserStripArrowAt(kBox, {.columns = std::span{three}.first(2)}, {.column = 389, .row = 174}) ==
                nextstep::BarArrow::None,
        kName, "the strip's arrows are where WebKit draws them, and it has none while every column shows");
}

}  // namespace

int main() {
  TestPlaces();
  TestHits();
  TestThreeColumns();
  TestTwoColumns();
  return prvsly::test::Finish();
}
