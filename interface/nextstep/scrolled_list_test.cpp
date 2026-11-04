//
// scrolled_list_test.cpp
//
// Tests the kit's selection list in a scroller (interface/nextstep/scrolled_list.hpp):
// where its view is and what is drawn in it, the row a pixel lies in with the
// rows scrolled or not, the arrows of its scroller where they are drawn and
// none while the rows fit, and how many rows it shows at once.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "interface/nextstep/scrolled_list.hpp"
#include "interface/nextstep/test_screen.hpp"

#include "prvsly_kit_pictures.hpp"
#include "prvsly_kit_tokens.hpp"

#include <array>
#include <cstddef>
#include <string_view>

namespace {

namespace kit = prvsly::kit;
namespace nextstep = prvsly::nextstep;
using nextstep::Color565;
using nextstep::Rect;
using prvsly::test::Check;

constexpr const char *kName = "nextstep scrolled list";
using Screen = nextstep::testing::TestScreen<360, 160>;
/// The scroller, 300 by 120 as the mockup's list of sizes is.
constexpr Rect kBox{.left = 20, .top = 20, .width = 300, .height = 120};
/// Rows enough to run past the view.
constexpr std::array<std::string_view, 12> kMany{"a", "b", "c", "d", "e", "f", "g", "h", "i", "j", "k", "l"};
/// Rows that fit.
constexpr std::array<std::string_view, 2> kFew{"a", "b"};
/// The row chosen in the drawing: the third.
constexpr std::size_t kChosen = 2;
/// How far into the view a click lands: well inside a row and off its words.
constexpr int kInside = 5;

void TestDrawing() {
  Screen screen{kit::kDesktop};
  const Rect view = nextstep::DrawScrolledList(screen.canvas, kBox, {.rows = kMany, .chosen = kChosen});
  const Rect content = nextstep::ScrollerContent(kBox);
  Check(view.left == content.left && view.top == content.top && view.width == content.width && view.height == content.height, kName,
        "the view returned is the scroller's content");
  const int chosen_top = view.top + (static_cast<int>(kChosen) * kit::kListRow);
  const int column = view.left + view.width - kInside;
  Check(screen.At(column, chosen_top + kInside) == Color565(kit::kWhite) && screen.At(column, view.top + kInside) == Color565(kit::kLight),
        kName, "the chosen row is white on the light gray list");
}

void TestHits() {
  const Rect view = nextstep::ScrollerContent(kBox);
  const auto row_at = [&](int column, int row, int scrolled) {
    return nextstep::ScrolledListRowAt(kBox, {.count = kMany.size(), .scrolled = scrolled}, {.column = view.left + column, .row = view.top + row});
  };
  Check(row_at(kInside, 0, 0) == 0 && row_at(kInside, kit::kListRow - 1, 0) == 0 && row_at(kInside, kit::kListRow, 0) == 1, kName,
        "a pixel in a row's band is that row, the bands kit::kListRow apart from the view's top");
  Check(row_at(kInside, 0, 2 * kit::kListRow) == 2, kName, "scrolled rows move up under the pixels");
  Check(!row_at(-kInside, 0, 0) && !row_at(view.width, 0, 0) && !row_at(kInside, -1, 0) && !row_at(kInside, view.height, 0), kName,
        "none on the bar or outside the view");
  Check(!nextstep::ScrolledListRowAt(kBox, {.count = kFew.size()}, {.column = view.left + kInside, .row = view.top + (2 * kit::kListRow)}), kName,
        "and none below the last row");
}

void TestArrows() {
  Screen screen{kit::kDesktop};
  const Rect view = nextstep::DrawScrolledList(screen.canvas, kBox, {.rows = kMany});
  nextstep::Point down{};
  nextstep::Point up{};
  for (int row = view.top; row < view.top + view.height; ++row) {
    for (int column = view.left - kit::kScroller; column < view.left; ++column) {
      if (screen.Holds(kit::kArrowDown, {.column = column, .row = row})) {
        down = {.column = column + 1, .row = row + 1};
      }
      if (screen.Holds(kit::kArrowUp, {.column = column, .row = row})) {
        up = {.column = column + 1, .row = row + 1};
      }
    }
  }
  Check(down.row != 0 && nextstep::ScrolledListArrowAt(kBox, {.count = kMany.size()}, down) == nextstep::BarArrow::Forward &&
            nextstep::ScrolledListArrowAt(kBox, {.count = kMany.size()}, up) == nextstep::BarArrow::Back &&
            nextstep::ScrolledListArrowAt(kBox, {.count = kMany.size()}, {.column = view.left + kInside, .row = view.top + kInside}) ==
                nextstep::BarArrow::None,
        kName, "the scroller has its arrows where they are drawn");
  Check(nextstep::ScrolledListArrowAt(kBox, {.count = kFew.size()}, down) == nextstep::BarArrow::None, kName, "and none while the rows fit");
}

void TestRowsInView() {
  Check(nextstep::ScrolledListRowsInView(kBox) == nextstep::ScrollerContent(kBox).height / kit::kListRow, kName,
        "the whole rows that fit the view are shown at once");
}

}  // namespace

int main() {
  TestDrawing();
  TestHits();
  TestArrows();
  TestRowsInView();
  return prvsly::test::Finish();
}
