//
// parts_test.cpp
//
// Tests the parts the F12 menu's panels are built from (interface/nextstep/
// group.hpp, list.hpp, choices.hpp, field.hpp and the canvas's clip) against
// how WebKit draws `fieldset.group`, `.options`, `.choice` and `input.entry`
// with the kit, TeX Gyre Heros and Inconsolata (Playwright 1.64.1): the
// groove and the name over it, a list's rows and the chosen one, a row of
// cells and the widths they take, and a field's words and the ring round it.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "interface/nextstep/choices.hpp"
#include "interface/nextstep/field.hpp"
#include "interface/nextstep/group.hpp"
#include "interface/nextstep/list.hpp"
#include "interface/nextstep/test_screen.hpp"

#include "prvsly_kit_tokens.hpp"

#include <array>
#include <string_view>

namespace {

namespace kit = prvsly::kit;
using prvsly::nextstep::Choice;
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

void TestChoices() {
  Screen screen{kit::kLight};
  constexpr std::array<Choice, 3> kCells{{{.label = "HIH"}, {.label = "Turbo Color", .chosen = true}, {.label = "HIH"}}};
  Check(prvsly::nextstep::ChoicesHeight() == 26 && prvsly::nextstep::ChoicesWidth(kCells) == 200, kName,
        "cells are 26 tall, and these three 200 wide, as WebKit's 60, 80.281 and 60 add up");
  prvsly::nextstep::DrawChoices(screen.canvas, {.column = 10, .row = 100}, kCells);
  Check(screen.At(10, 100) == Color565(kit::kWhite) && screen.At(70, 100) == Color565(kit::kWhite) &&
            screen.At(150, 100) == Color565(kit::kWhite) && screen.At(149, 120) == Color565(kit::kBlack) &&
            screen.At(209, 120) == Color565(kit::kBlack),
        kName, "the cells touch at 70 and 150 and end at 210, where WebKit puts their edges");
  const Ink first = screen.InkIn({.left = 13, .top = 103, .width = 54, .height = 20}, Color565(kit::kLight), Color565(kit::kBlack));
  Check(first.left == 30 && first.right == 49 && first.top == 109 && first.bottom == 117, kName,
        "a cell's words are centered where WebKit sets them");
  Check(screen.At(100, 104) == Color565(kit::kWhite), kName, "the chosen cell is white");
}

void TestField() {
  Screen screen{kit::kLight};
  const Rect box{.left = 230, .top = 100, .width = 120, .height = prvsly::nextstep::FieldHeight()};
  prvsly::nextstep::DrawField(screen.canvas, box, {.text = "HIH", .focused = true});
  Check(box.height == 20 && screen.At(230, 110) == Color565(kit::kDark) && screen.At(300, 103) == Color565(kit::kWhite), kName,
        "a field is 20 tall, white in its sunken edge");
  const Ink words = screen.InkIn({.left = 233, .top = 102, .width = 114, .height = 16}, Color565(kit::kWhite), Color565(kit::kBlack));
  Check(words.top == 106 && words.bottom == 113 && words.left == 236, kName, "its words stand where WebKit sets them, in Inconsolata");
  Check(screen.At(228, 110) == Color565(kit::kBlack) && screen.At(351, 110) == Color565(kit::kBlack) &&
            screen.At(300, 98) == Color565(kit::kBlack) && screen.At(300, 121) == Color565(kit::kBlack) &&
            screen.At(229, 110) == Color565(kit::kLight),
        kName, "the keyboard's ring goes round it a pixel clear, where WebKit draws it");
  Screen narrow{kit::kLight};
  prvsly::nextstep::DrawField(narrow.canvas, {.left = 10, .top = 10, .width = 30, .height = 20}, {.text = "a text far too long for it"});
  Check(narrow.InkIn({.left = 0, .top = 0, .width = 400, .height = 160}, Color565(kit::kLight), Color565(kit::kBlack)).right < 40, kName,
        "words too long for a field are cut at its edge");

  // The insertion point after "HIH": the words begin at 236 and Inconsolata
  // sets each character 6 wide, so it stands at 254, through the field's
  // line from 104 to 115.
  Screen typing{kit::kLight};
  prvsly::nextstep::DrawField(typing.canvas, box, {.text = "HIH", .caret = 3});
  bool column = true;
  for (int row = 104; row < 116; ++row) {
    column = column && typing.At(254, row) == Color565(kit::kBlack);
  }
  Check(column && typing.At(254, 103) == Color565(kit::kWhite) && typing.At(254, 116) == Color565(kit::kWhite) &&
            typing.At(255, 110) == Color565(kit::kWhite),
        kName, "the insertion point is one column of black through the field's line, after the words");
  Screen start{kit::kLight};
  prvsly::nextstep::DrawField(start.canvas, box, {.caret = 0});
  Check(start.At(236, 110) == Color565(kit::kBlack) && start.At(237, 110) == Color565(kit::kWhite), kName,
        "in an empty field it stands where the words begin");

  // A placeholder: WebKit's gray, 0xA9A9A9, where the words would stand.
  constexpr std::uint32_t kPlaceholderGray = 0xA9A9A9U;
  Screen empty{kit::kLight};
  prvsly::nextstep::DrawField(empty.canvas, box, {.placeholder = "HIH"});
  const Rect inside{.left = 233, .top = 102, .width = 114, .height = 16};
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
  TestChoices();
  TestField();
  return prvsly::test::Finish();
}
