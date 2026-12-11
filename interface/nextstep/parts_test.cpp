//
// parts_test.cpp
//
// Tests the parts the Control Board's panels are built from (interface/nextstep/
// group.hpp, list.hpp, thing.hpp, field.hpp and the canvas's clip) against
// how WebKit draws `fieldset.group`, `.options`, `nx-thing` and `input.entry`
// with the kit and TeX Gyre Heros (Playwright 1.64.1): the
// groove and the name over it, a list's rows and the chosen one, a thing's
// mark, picture and name, and a field's words and the ring round it.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "interface/nextstep/field.hpp"
#include "interface/nextstep/group.hpp"
#include "interface/nextstep/list.hpp"
#include "interface/nextstep/pictures.hpp"
#include "interface/nextstep/test_screen.hpp"
#include "interface/nextstep/thing.hpp"

#include "prvsly_kit_pictures.hpp"
#include "prvsly_kit_tokens.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace {

namespace kit = prvsly::kit;
using prvsly::nextstep::Color565;
using prvsly::nextstep::Rect;
using prvsly::nextstep::testing::Ink;
using prvsly::test::Check;

constexpr const char *kName = "nextstep parts";
using Screen = prvsly::nextstep::testing::TestScreen<400, 160>;

void TestClip() {
  Screen screen{kit::kWhite};
  prvsly::nextstep::Canvas clipped = screen.canvas.Clipped({.left = 10, .top = 10, .width = 5, .height = 5});
  clipped.Fill({.left = 0, .top = 0, .width = 400, .height = 160}, Color565(kit::kBlack));
  clipped.Set({.column = 20, .row = 20}, Color565(kit::kBlack));
  const Ink ink = screen.InkIn({.width = 400, .height = 160}, Color565(kit::kWhite), Color565(kit::kBlack));
  Check(ink.left == 10 && ink.right == 14 && ink.top == 10 && ink.bottom == 14, kName,
        "a clipped canvas draws only inside its rectangle, in the same columns and rows");
}

void TestGroup() {
  Screen screen{kit::kLight};
  const Rect box{.left = 10, .top = 10, .width = 200, .height = 50};
  prvsly::nextstep::DrawGroup(screen.canvas, box, "HIH");
  Check(screen.At(40, 18) == Color565(kit::kDark) && screen.At(40, 19) == Color565(kit::kWhite) &&
            screen.At(40, 58) == Color565(kit::kDark) && screen.At(40, 59) == Color565(kit::kWhite) &&
            screen.At(40, 17) == Color565(kit::kLight),
        kName, "the groove runs from half a line down to the foot, as WebKit draws it");
  Check(screen.At(93, 18) == Color565(kit::kDark) && screen.At(94, 18) == Color565(kit::kLight) &&
            screen.At(125, 18) == Color565(kit::kLight) && screen.At(126, 18) == Color565(kit::kDark),
        kName, "the name's gray hides the groove from column 94 to 125");
  const Ink name = screen.InkIn({.left = 94, .top = 10, .width = 32, .height = 16}, Color565(kit::kLight), Color565(kit::kBlack));
  Check(name.top == 14 && name.bottom == 22 && name.left == 100 && name.right == 119, kName, "the name stands where WebKit sets it");
  const Rect content = prvsly::nextstep::GroupContent(box);
  Check(content.left == 22 && content.top == 28 && content.width == 176 && content.height == 20, kName,
        "the parts go where WebKit puts them, 12 in and 18 down");
}

void TestList() {
  Screen screen{kit::kLight};
  constexpr std::array<std::string_view, 4> kRows{"HIH", "HIH", "HIH", "HIH"};
  prvsly::nextstep::DrawList(screen.canvas, {.left = 230, .top = 10, .width = 150, .height = 50}, {.rows = kRows, .chosen = 1});
  const Ink plain = screen.InkIn({.left = 230, .top = 10, .width = 150, .height = 15}, Color565(kit::kLight), Color565(kit::kBlack));
  // The words begin at 232, the inset in. An H's stem begins just short of a
  // pixel later, and that pixel WebKit's rasterizer inks faintly where
  // stb_truetype leaves it, so its first ink is 232 or 233.
  Check(plain.top == 13 && plain.bottom == 21 && plain.left >= 232 && plain.left <= 233, kName,
        "a row's words stand where WebKit sets them, 15 rows to a row");
  const Ink chosen = screen.InkIn({.left = 230, .top = 25, .width = 150, .height = 15}, Color565(kit::kWhite), Color565(kit::kBlack));
  Check(screen.At(370, 25) == Color565(kit::kWhite) && screen.At(370, 39) == Color565(kit::kWhite) &&
            screen.At(370, 24) == Color565(kit::kLight) && screen.At(370, 40) == Color565(kit::kLight) && chosen.top == 28 &&
            chosen.bottom == 36,
        kName, "the chosen row is black words on white in the light gray list");
  const Ink cut = screen.InkIn({.left = 230, .top = 55, .width = 150, .height = 10}, Color565(kit::kLight), Color565(kit::kBlack));
  Check(cut.top == 58 && cut.bottom == 59, kName, "the fourth row is cut at the list's foot");
}

/**
 * @brief Whether a pixel lies strictly between the window's gray and white,
 *        as a smoothed edge of the mark does.
 * @param pixel The pixel, RGB565.
 * @return `true` for a gray lighter than the window's and darker than white.
 */
bool Between(std::uint16_t pixel) { return pixel > Color565(kit::kLight) && pixel < Color565(kit::kWhite); }

void TestThing() {
  // The Machine panel's NeXTstation chosen and NeXTcube not, as WebKit lays
  // them out at slot 472, 61 and name 467, 115, and slot 344, 61 and name
  // 339, 115, moved by 441, 59 and by 113, 59.
  Screen screen{kit::kLight};
  prvsly::nextstep::DrawThing(screen.canvas,
                              {.slot = {.left = 31, .top = 2, .width = 66, .height = 54}, .name = {.left = 26, .top = 56, .width = 76, .height = 22}},
                              {.name = "NeXTstation", .chosen = true});
  Check(screen.At(60, 2) == Color565(kit::kWhite) && screen.At(31, 2) == Color565(kit::kLight) &&
            screen.At(32, 2) == Color565(kit::kLight) && Between(screen.At(33, 2)) && Between(screen.At(32, 3)) &&
            Between(screen.At(31, 4)) && screen.At(31, 7) == Color565(kit::kWhite),
        kName, "the slot's top corners are rounded by 5 and smoothed, where WebKit draws them");
  Check(screen.At(30, 51) == Color565(kit::kLight) && screen.At(30, 53) == Color565(kit::kWhite) &&
            screen.At(27, 55) == Color565(kit::kLight) && screen.At(28, 55) == Color565(kit::kWhite) &&
            screen.At(97, 51) == Color565(kit::kLight) && screen.At(97, 54) == Color565(kit::kWhite),
        kName, "the crooks where the slot meets the name are filled with a hard concave curve, as WebKit's gradient draws them");
  Check(screen.At(25, 61) == Color565(kit::kLight) && screen.At(26, 61) == Color565(kit::kWhite) &&
            screen.At(60, 77) == Color565(kit::kWhite) && screen.At(60, 78) == Color565(kit::kLight) &&
            Between(screen.At(28, 56)) && Between(screen.At(28, 77)) && screen.At(101, 61) == Color565(kit::kWhite) &&
            screen.At(102, 61) == Color565(kit::kLight),
        kName, "the name's mark has all four corners rounded, from column 26 to 101 and row 56 to 77");

  Screen plain{kit::kLight};
  prvsly::nextstep::DrawThing(plain.canvas,
                              {.slot = {.left = 31, .top = 2, .width = 66, .height = 54}, .name = {.left = 26, .top = 56, .width = 76, .height = 22}},
                              {.picture = &kit::kNextcube, .name = "NeXTcube"});
  const Ink name = plain.InkIn({.left = 26, .top = 56, .width = 76, .height = 22}, Color565(kit::kLight), Color565(kit::kBlack));
  // The N's stem begins just short of column 37, and column 36 WebKit inks
  // faintly where stb_truetype leaves it, as with the list's H above.
  Check(name.top == 63 && name.bottom == 72 && name.left >= 36 && name.left <= 37 && name.right == 91, kName,
        "a name is centered on its line where WebKit sets it");
  Screen picture{kit::kLight};
  prvsly::nextstep::DrawPicture(picture.canvas, {.column = 40, .row = 6}, kit::kNextcube);
  Check(plain.InkIn({.left = 31, .top = 2, .width = 66, .height = 54}, Color565(kit::kLight), Color565(kit::kBlack)).top == 6 &&
            std::equal(plain.pixels.begin(), plain.pixels.begin() + (static_cast<std::ptrdiff_t>(56) * 400), picture.pixels.begin()),
        kName, "its picture stands 9 in and 4 down in its slot, as WebKit centers it, and an unchosen thing has no mark");
}

void TestField() {
  Screen screen{kit::kLight};
  const Rect box{.left = 230, .top = 100, .width = 120, .height = prvsly::nextstep::FieldHeight()};
  prvsly::nextstep::DrawField(screen.canvas, box, {.text = "HIH", .focused = true});
  Check(box.height == 25 && screen.At(230, 110) == Color565(kit::kDark) && screen.At(300, 103) == Color565(kit::kWhite), kName,
        "a field is 25 tall, white in its sunken edge");
  const Ink words = screen.InkIn({.left = 233, .top = 102, .width = 114, .height = 21}, Color565(kit::kWhite), Color565(kit::kBlack));
  // The words begin at 236, the edge and the padding in. The first H's stem
  // begins just short of a pixel later, which WebKit inks from 237 and
  // stb_truetype may ink faintly at 236, as with the list's H above.
  Check(words.top == 109 && words.bottom == 117 && words.left >= 236 && words.left <= 237, kName,
        "its words stand where WebKit sets them, in TeX Gyre Heros");
  Check(screen.At(228, 110) == Color565(kit::kBlack) && screen.At(351, 110) == Color565(kit::kBlack) &&
            screen.At(300, 98) == Color565(kit::kBlack) && screen.At(300, 126) == Color565(kit::kBlack) &&
            screen.At(229, 110) == Color565(kit::kLight),
        kName, "the keyboard's ring goes round it a pixel clear, where WebKit draws it");
  Screen narrow{kit::kLight};
  prvsly::nextstep::DrawField(narrow.canvas, {.left = 10, .top = 10, .width = 30, .height = prvsly::nextstep::FieldHeight()},
                              {.text = "a text far too long for it"});
  Check(narrow.InkIn({.left = 0, .top = 0, .width = 400, .height = 160}, Color565(kit::kLight), Color565(kit::kBlack)).right < 40, kName,
        "words too long for a field are cut at its edge");

  // The insertion point after "HIH": the words begin at 236 and WebKit sets
  // "HIH" in TeX Gyre Heros at 12 pixels 20.664 wide, so it stands at 257,
  // through the field's line from 104 to 120.
  Screen typing{kit::kLight};
  prvsly::nextstep::DrawField(typing.canvas, box, {.text = "HIH", .caret = 3});
  bool column = true;
  for (int row = 104; row < 121; ++row) {
    column = column && typing.At(257, row) == Color565(kit::kBlack);
  }
  Check(column && typing.At(257, 103) == Color565(kit::kWhite) && typing.At(257, 121) == Color565(kit::kWhite) &&
            typing.At(258, 110) == Color565(kit::kWhite),
        kName, "the insertion point is one column of black through the field's line, after the words");
  Screen start{kit::kLight};
  prvsly::nextstep::DrawField(start.canvas, box, {.caret = 0});
  Check(start.At(236, 110) == Color565(kit::kBlack) && start.At(237, 110) == Color565(kit::kWhite), kName,
        "in an empty field it stands where the words begin");

  // A placeholder: WebKit's gray, 0xA9A9A9, where the words would stand.
  constexpr std::uint32_t kPlaceholderGray = 0xA9A9A9U;
  Screen empty{kit::kLight};
  prvsly::nextstep::DrawField(empty.canvas, box, {.placeholder = "HIH"});
  const Rect inside{.left = 233, .top = 102, .width = 114, .height = 21};
  const Ink gray = empty.InkIn(inside, Color565(kit::kWhite), Color565(kPlaceholderGray));
  bool lighter = true;
  for (int down = inside.top; down < inside.top + inside.height; ++down) {
    for (int across = inside.left; across < inside.left + inside.width; ++across) {
      lighter = lighter && empty.At(across, down) >= Color565(kPlaceholderGray);
    }
  }
  Check(gray.top == words.top && gray.bottom == words.bottom && gray.left == words.left && lighter, kName,
        "an empty field shows its placeholder where the words stand, in WebKit's gray");
  Screen filled{kit::kLight};
  prvsly::nextstep::DrawField(filled.canvas, box, {.text = "HIH", .placeholder = "none"});
  Screen plain{kit::kLight};
  prvsly::nextstep::DrawField(plain.canvas, box, {.text = "HIH"});
  Check(filled.pixels == plain.pixels, kName, "and none once it has words");
}

}  // namespace

int main() {
  TestClip();
  TestGroup();
  TestList();
  TestThing();
  TestField();
  return prvsly::test::Finish();
}
