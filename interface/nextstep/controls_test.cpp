//
// controls_test.cpp
//
// Tests the kit's buttons and two-state buttons (interface/nextstep/
// button.hpp and two_state.hpp) against how WebKit draws them with the kit
// and TeX Gyre Heros (Playwright 1.64.1): a button's size, its edge plain
// and pressed, where its words and the Return-key symbol stand, a disabled
// one's words, a switch's and a radio button's bitmap and words, and a
// picture drawn as art into a smaller box, as the kit's `.art` draws it.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/memory/span_at.hpp"
#include "core/testing/check.hpp"
#include "interface/nextstep/button.hpp"
#include "interface/nextstep/pictures.hpp"
#include "interface/nextstep/test_screen.hpp"
#include "interface/nextstep/two_state.hpp"

#include "prvsly_kit_pictures.hpp"
#include "prvsly_kit_tokens.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace {

namespace kit = prvsly::kit;
using prvsly::nextstep::Button;
using prvsly::nextstep::ButtonHeight;
using prvsly::nextstep::ButtonState;
using prvsly::nextstep::ButtonWidth;
using prvsly::nextstep::Color565;
using prvsly::nextstep::DrawButton;
using prvsly::nextstep::DrawTwoState;
using prvsly::nextstep::TwoState;
using prvsly::nextstep::TwoStateKind;
using prvsly::nextstep::TwoStateWidth;
using prvsly::test::Check;

constexpr const char *kName = "nextstep controls";
using Screen = prvsly::nextstep::testing::TestScreen<120, 40>;
constexpr int kLeft = 4;  ///< Where each part is drawn.
constexpr int kTop = 3;
/// The rows of a button's capitals below its top, as WebKit sets them with
/// the kit's cap lift, in the middle of its 25 rows: `8` to `16`; a
/// two-state button's below its line's top: `4` to `12`.
constexpr int kButtonCapitalTop = 8;
constexpr int kButtonCapitalBottom = 16;
constexpr int kTwoStateCapitalTop = 4;
constexpr int kTwoStateCapitalBottom = 12;
/// Where WebKit puts the Return-key symbol in a button reading "HIH": `43`
/// columns and `8` rows from the button's corner, on the lifted line.
constexpr int kReturnKeyLeft = 43;
constexpr int kReturnKeyTop = 8;

void TestSize() {
  Check(ButtonHeight() == 25, kName, "a button is 25 rows tall, a line of normal height in its padding and edge");
  Check(ButtonWidth({.label = "HIH"}) == 51 && ButtonWidth({.label = "Download"}) == 83, kName,
        "as wide as its words and padding, WebKit's 50.672 and 83.234 drawn");
  Check(ButtonWidth({.label = "HIH", .returns = true}) == 73, kName, "and one that returns 22 more, gap and symbol");
  Check(TwoStateWidth({.label = "HIH"}) == 43, kName, "a switch and its words, WebKit's 42.672 drawn");
}

void TestButton() {
  Screen plain{kit::kWhite};
  DrawButton(plain.canvas, {.column = kLeft, .row = kTop}, {.label = "HIH"});
  const int bottom = kTop + ButtonHeight() - 1;
  Check(plain.At(kLeft, kTop) == Color565(kit::kWhite) && plain.At(kLeft + 1, bottom) == Color565(kit::kBlack) &&
            plain.At(kLeft + 3, kTop + 3) == Color565(kit::kLight),
        kName, "a button is the window's gray in the raised edge");
  const prvsly::nextstep::testing::Ink words =
      plain.InkIn({.left = kLeft + 2, .top = kTop + 2, .width = ButtonWidth({.label = "HIH"}) - 4, .height = ButtonHeight() - 4},
                  Color565(kit::kLight), Color565(kit::kBlack));
  Check(words.top == kTop + kButtonCapitalTop && words.bottom == kTop + kButtonCapitalBottom &&
            words.left >= kLeft + kit::kEdgeBorder + kit::kButtonPadInline,
        kName, "its words stand where WebKit sets them");

  Screen pressed{kit::kWhite};
  DrawButton(pressed.canvas, {.column = kLeft, .row = kTop}, {.label = "HIH", .state = ButtonState::Pressed});
  const prvsly::nextstep::testing::Ink moved =
      pressed.InkIn({.left = kLeft + 2, .top = kTop + 2, .width = ButtonWidth({.label = "HIH"}) - 4, .height = ButtonHeight() - 4},
                    Color565(kit::kLight), Color565(kit::kBlack));
  Check(pressed.At(kLeft, kTop) == Color565(kit::kDark) && moved.top == words.top + kit::kButtonPress &&
            moved.left == words.left + kit::kButtonPress,
        kName, "pressed, it is sunken and its words move a pixel right and down");

  Screen disabled{kit::kWhite};
  DrawButton(disabled.canvas, {.column = kLeft, .row = kTop}, {.label = "HIH", .state = ButtonState::Disabled});
  const prvsly::nextstep::testing::Ink gray =
      disabled.InkIn({.left = kLeft + 2, .top = kTop + 2, .width = ButtonWidth({.label = "HIH"}) - 4, .height = ButtonHeight() - 4},
                   Color565(kit::kLight), Color565(kit::kDark));
  Check(gray.top == words.top && disabled.At(kLeft, kTop) == Color565(kit::kWhite) &&
            disabled.InkIn({.left = kLeft + 2, .top = kTop + 2, .width = 40, .height = 20}, Color565(kit::kLight), Color565(kit::kBlack)).other,
        kName, "disabled, it stays raised with dark gray words");
}

void TestReturnKey() {
  Screen screen{kit::kWhite};
  DrawButton(screen.canvas, {.column = kLeft, .row = kTop}, {.label = "HIH", .returns = true});
  const prvsly::nextstep::testing::Ink symbol =
      screen.InkIn({.left = kLeft + kReturnKeyLeft - 2, .top = kTop + 2, .width = kit::kReturnKey.width + 4, .height = ButtonHeight() - 4},
                   Color565(kit::kLight), Color565(kit::kBlack));
  Check(symbol.left == kLeft + kReturnKeyLeft && symbol.top == kTop + kReturnKeyTop, kName,
        "the Return-key symbol stands where WebKit puts it, after the gap and dropped a pixel");
}

void TestTwoState() {
  Screen on{kit::kLight};
  DrawTwoState(on.canvas, {.column = kLeft, .row = kTop}, {.label = "HIH", .on = true});
  Check(on.Holds(kit::kSwitchOn, {.column = kLeft, .row = kTop + 1}), kName, "a switch is its bitmap, on, half a pixel down rounded to one");
  const prvsly::nextstep::testing::Ink words =
      on.InkIn({.left = kLeft + kit::kTwoState + 1, .top = kTop, .width = 40, .height = kit::kLine}, Color565(kit::kLight), Color565(kit::kBlack));
  Check(words.top == kTop + kTwoStateCapitalTop && words.bottom == kTop + kTwoStateCapitalBottom &&
            words.left >= kLeft + kit::kTwoState + kit::kTwoStateGap,
        kName, "its words stand after the gap, where WebKit sets them");
  Screen radio{kit::kLight};
  DrawTwoState(radio.canvas, {.column = kLeft, .row = kTop}, {.label = "HIH", .kind = TwoStateKind::Radio, .disabled = true});
  Check(radio.Holds(kit::kRadio, {.column = kLeft, .row = kTop + 1}) &&
            radio.InkIn({.left = kLeft + kit::kTwoState + 1, .top = kTop, .width = 40, .height = kit::kLine}, Color565(kit::kLight),
                        Color565(kit::kBlack)).other,
        kName, "a disabled radio button keeps its bitmap and grays its words");
}

void TestInvalidPicture() {
  Screen screen{kit::kWhite};
  constexpr std::array<std::uint32_t, 3> kThree{0xFF000000U, 0xFF000000U, 0xFF000000U};
  prvsly::nextstep::DrawPicture(screen.canvas, {.column = 1, .row = 1}, {.width = 2, .height = 2, .pixels = kThree});
  prvsly::nextstep::DrawPicture(screen.canvas, {.column = 1, .row = 1}, {.width = 0, .height = 3, .pixels = kThree});
  Check(!screen.InkIn({.width = 120, .height = 40}, Color565(kit::kWhite), Color565(kit::kBlack)).other &&
            screen.InkIn({.width = 120, .height = 40}, Color565(kit::kWhite), Color565(kit::kBlack)).bottom < 0,
        kName, "a picture whose pixels don't match its size, or with no width, draws nothing");
}

void TestArt() {
  // WebKit draws Previously's 157 by 192 picture into a 48 by 48 `.art` box
  // over columns 4 to 43 and every row, each pixel the picture's under its
  // middle, measured against Playwright 1.64.1's WebKit on November 1, 2026.
  constexpr int kBox = 48;
  constexpr int kFirstColumn = 4;
  constexpr int kColumns = 40;
  using ArtScreen = prvsly::nextstep::testing::TestScreen<60, 60>;
  ArtScreen screen{kit::kLight};
  prvsly::nextstep::DrawArt(screen.canvas, {.left = kLeft, .top = kTop, .width = kBox, .height = kBox}, kit::kPreviously);
  bool same = true;
  for (int row = 0; row < kBox; ++row) {
    for (int column = 0; column < kBox; ++column) {
      std::uint16_t expected = Color565(kit::kLight);
      if (column >= kFirstColumn && column < kFirstColumn + kColumns) {
        const int from_column = ((2 * (column - kFirstColumn)) + 1) * kit::kPreviously.width / (2 * kColumns);
        const int from_row = ((2 * row) + 1) * kit::kPreviously.height / (2 * kBox);
        const std::uint32_t pixel =
            prvsly::At(kit::kPreviously.pixels, static_cast<std::size_t>((from_row * kit::kPreviously.width) + from_column));
        const auto opacity = static_cast<std::uint8_t>(pixel >> kit::kPictureAlphaShift);
        expected = opacity == 0 ? expected : (opacity == 0xFF ? Color565(pixel) : screen.At(kLeft + column, kTop + row));
      }
      same = same && screen.At(kLeft + column, kTop + row) == expected;
    }
  }
  Check(same, kName, "a picture drawn as art takes the columns and the pixels WebKit gives it");
  ArtScreen empty{kit::kLight};
  prvsly::nextstep::DrawArt(empty.canvas, {.left = kLeft, .top = kTop, .width = 0, .height = kBox}, kit::kPreviously);
  Check(empty.InkIn({.width = 60, .height = 60}, Color565(kit::kLight), Color565(kit::kBlack)).bottom < 0, kName,
        "and into a box without width, nothing");
}

void TestOpacityAndPart() {
  // A row of four: black, red, green and blue, each opaque and each exact in
  // RGB565.
  static constexpr std::array<std::uint32_t, 4> kRow{0xFF000000U, 0xFFFF0000U, 0xFF00FF00U, 0xFF0000FFU};
  constexpr kit::Picture kFour{.width = 4, .height = 1, .pixels = kRow};
  Screen faded{kit::kWhite};
  prvsly::nextstep::DrawPicture(faded.canvas, {.column = kLeft, .row = kTop}, kFour, 0);
  Check(faded.At(kLeft, kTop) == Color565(kit::kWhite), kName, "a picture drawn with no opacity leaves what is under it");
  prvsly::nextstep::DrawPicture(faded.canvas, {.column = kLeft, .row = kTop}, kFour, prvsly::nextstep::kFullCoverage);
  Check(faded.At(kLeft, kTop) == Color565(0x000000U), kName, "and with all of it covers it");
  Screen half{kit::kWhite};
  prvsly::nextstep::DrawPicture(half.canvas, {.column = kLeft, .row = kTop}, kFour, 0x80);
  Check(half.At(kLeft, kTop) != Color565(kit::kWhite) && half.At(kLeft, kTop) != Color565(0x000000U), kName,
        "and with half of it mixes the two");
  Screen stretched{kit::kWhite};
  // The first two pixels stretched over four columns, and then squeezed into one.
  prvsly::nextstep::DrawPart(stretched.canvas, {.left = kLeft, .top = kTop, .width = 4, .height = 1}, kFour,
                             {.left = 0, .top = 0, .width = 2, .height = 1});
  prvsly::nextstep::DrawPart(stretched.canvas, {.left = kLeft, .top = kTop + 1, .width = 1, .height = 1}, kFour,
                             {.left = 0, .top = 0, .width = 2, .height = 1});
  Check(stretched.At(kLeft, kTop) == Color565(0x000000U) && stretched.At(kLeft + 1, kTop) == Color565(0x000000U) &&
            stretched.At(kLeft + 2, kTop) == Color565(0xFF0000U) && stretched.At(kLeft + 3, kTop) == Color565(0xFF0000U),
        kName, "a part stretched takes the part's pixel under each pixel's middle");
  Check(stretched.At(kLeft, kTop + 1) == Color565(0xFF0000U), kName, "and squeezed, the one under the middle of the box");
  Screen outside{kit::kWhite};
  prvsly::nextstep::DrawPart(outside.canvas, {.left = kLeft, .top = kTop, .width = 4, .height = 1}, kFour,
                             {.left = 3, .top = 0, .width = 2, .height = 1});
  prvsly::nextstep::DrawPart(outside.canvas, {.left = kLeft, .top = kTop, .width = 4, .height = 1}, kFour,
                             {.left = 0, .top = 0, .width = 0, .height = 1});
  Check(outside.At(kLeft, kTop) == Color565(kit::kWhite) && outside.At(kLeft + 3, kTop) == Color565(kit::kWhite), kName,
        "a part reaching outside the picture, or without width, draws nothing");
}

void TestBoards() {
  using prvsly::nextstep::BoardPicture;
  using prvsly::nextstep::BoardSize;
  Check(&BoardPicture(PRVSLY_BOARD_PI4) == &kit::kBoardPi4 && &BoardPicture(PRVSLY_BOARD_CM4) == &kit::kBoardCm4 &&
            &BoardPicture(PRVSLY_BOARD_CM5) == &kit::kBoardCm5 && &BoardPicture(PRVSLY_BOARD_PI5) == &kit::kBoardPi5,
        kName, "each board has its own drawing");
  Check(&BoardPicture(PRVSLY_BOARD_PI4, BoardSize::Boot) == &kit::kBoardPi4X2 &&
            &BoardPicture(PRVSLY_BOARD_CM4, BoardSize::Boot) == &kit::kBoardCm4X2 &&
            &BoardPicture(PRVSLY_BOARD_CM5, BoardSize::Boot) == &kit::kBoardCm5X2 &&
            &BoardPicture(PRVSLY_BOARD_PI5, BoardSize::Boot) == &kit::kBoardPi5X2,
        kName, "and the boot screen its drawing at twice the size");
  Check(&BoardPicture(PRVSLY_BOARD_OTHER) == &kit::kBoardPi5 &&
            &BoardPicture(PRVSLY_BOARD_OTHER, BoardSize::Boot) == &kit::kBoardPi5X2,
        kName, "any other board wears the Pi 5's");
}

}  // namespace

int main() {
  TestInvalidPicture();
  TestArt();
  TestOpacityAndPart();
  TestBoards();
  TestSize();
  TestButton();
  TestReturnKey();
  TestTwoState();
  return prvsly::test::Finish();
}
