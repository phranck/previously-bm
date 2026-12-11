//
// menu_pointer_test.cpp
//
// Tests the Control Board's pointer (interface/f12/menu_pointer.hpp): NeXTSTEP's
// arrow drawn with its tip's black pixel where a click counts and its yellow
// edge round it, the picture under it put back when it is erased, and the
// tip kept inside the picture however far the mouse moves, its arrow cut
// at the picture's edge, in the mockup's picture and in the largest the
// menu's area takes.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/f12/menu_pointer.hpp"

#include "core/testing/check.hpp"

#include "prvsly_kit_tokens.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

namespace f12 = prvsly::f12;
namespace kit = prvsly::kit;
using prvsly::nextstep::Color565;
using prvsly::test::Check;

constexpr const char *kName = "control board pointer";

/** @brief A picture of the menu's size in the kit's gray. */
struct Picture {
  std::vector<std::uint16_t> pixels =
      std::vector<std::uint16_t>(static_cast<std::size_t>(f12::kPictureWidth) * f12::kPictureHeight, Color565(kit::kLight));

  /**
   * @brief One pixel.
   * @param column Its column.
   * @param row Its row.
   * @return It.
   */
  [[nodiscard]] std::uint16_t At(int column, int row) const {
    return pixels.at((static_cast<std::size_t>(row) * f12::kPictureWidth) + static_cast<std::size_t>(column));
  }
};

void TestArrow() {
  Picture picture;
  const std::vector<std::uint16_t> before = picture.pixels;
  f12::Pointer pointer;
  pointer.MoveTo({.column = 100, .row = 50});
  pointer.Draw(picture.pixels);
  Check(picture.At(100, 50) == Color565(kit::kBlack) && picture.At(99, 49) == Color565(f12::kPointerEdgeRgb) &&
            picture.At(101, 50) == Color565(f12::kPointerEdgeRgb) && picture.At(102, 50) == Color565(kit::kLight),
        kName, "the tip's black pixel stands where a click counts, its #ffd600 yellow edge round it, the rest left as it was");
  Check(picture.At(107, 57) == Color565(kit::kBlack) && picture.At(108, 57) == Color565(f12::kPointerEdgeRgb) &&
            picture.At(105, 63) == Color565(kit::kBlack) && picture.At(105, 64) == Color565(f12::kPointerEdgeRgb),
        kName, "the arrow is NeXTSTEP's, its widest row 8 black long and its tail at the foot");
  pointer.Erase(picture.pixels);
  Check(picture.pixels == before, kName, "erased, the picture is as it was");
  // Drawn anew where the arrow was, the picture is not the arrow's to change.
  std::ranges::fill(picture.pixels, Color565(kit::kWhite));
  pointer.Erase(picture.pixels);
  Check(picture.At(100, 50) == Color565(kit::kWhite), kName, "and erasing again leaves what was drawn since");
}

void TestEdges() {
  f12::Pointer pointer;
  Check(pointer.Tip().column == f12::kPictureWidth / 2 && pointer.Tip().row == f12::kPictureHeight / 2, kName,
        "the pointer starts in the picture's middle");
  pointer.MoveBy(-10000, -10000);
  Check(pointer.Tip().column == 0 && pointer.Tip().row == 0, kName, "it stops at the top left");
  pointer.MoveBy(10000, 10000);
  Check(pointer.Tip().column == f12::kPictureWidth - 1 && pointer.Tip().row == f12::kPictureHeight - 1, kName,
        "and at the bottom right");
  Picture picture;
  const std::vector<std::uint16_t> before = picture.pixels;
  pointer.Draw(picture.pixels);
  Check(picture.At(f12::kPictureWidth - 1, f12::kPictureHeight - 1) == Color565(kit::kBlack), kName,
        "there its arrow is cut at the picture's edge");
  pointer.Erase(picture.pixels);
  pointer.MoveTo({.column = 0, .row = 0});
  pointer.Draw(picture.pixels);
  pointer.Erase(picture.pixels);
  Check(picture.pixels == before, kName, "and drawn and erased in the corners, the picture is as it was");
}

void TestLargerArea() {
  constexpr f12::MenuSize kLargest{.width = f12::kAreaWidthMax, .height = f12::kAreaHeightMax};
  f12::Pointer pointer;
  pointer.SetArea(kLargest);
  Check(pointer.Tip().column == kLargest.width / 2 && pointer.Tip().row == kLargest.height / 2, kName,
        "a picture of another size puts the tip at its middle");
  pointer.MoveBy(10000, 10000);
  Check(pointer.Tip().column == kLargest.width - 1 && pointer.Tip().row == kLargest.height - 1, kName,
        "and the tip reaches that picture's bottom right");
  std::vector<std::uint16_t> pixels(static_cast<std::size_t>(kLargest.width) * static_cast<std::size_t>(kLargest.height), Color565(kit::kLight));
  pointer.Draw(pixels);
  Check(pixels.back() == Color565(kit::kBlack), kName, "where its arrow is drawn, row after row of that width");
  pointer.SetArea(kLargest);
  Check(pointer.Tip().column == kLargest.width - 1, kName, "the same size again leaves the tip where it is");
}

void TestButton() {
  f12::LeftButton button;
  Check(button.Take(false, true) == f12::ButtonStep::None && button.Take(false, false) == f12::ButtonStep::None, kName,
        "a button that stays up does nothing, however the pointer moves");
  Check(button.Take(true, false) == f12::ButtonStep::Pressed, kName, "down after up is a press");
  Check(button.Take(true, false) == f12::ButtonStep::None && button.Take(true, true) == f12::ButtonStep::Dragged &&
            button.Take(true, true) == f12::ButtonStep::Dragged,
        kName, "held with the pointer still is nothing, held while it moves is a drag, again and again");
  Check(button.Take(false, true) == f12::ButtonStep::Released && button.Take(false, true) == f12::ButtonStep::None, kName,
        "up after down is a release, wherever the pointer went, and once");
  button.Reset(true);
  Check(button.Take(true, true) == f12::ButtonStep::Dragged && button.Take(false, false) == f12::ButtonStep::Released, kName,
        "a button found held when the menu is shown is a drag, never a press: it clicks only once let go and pressed");
  button.Reset(false);
  Check(button.Take(false, false) == f12::ButtonStep::None, kName, "and one found up starts from there");
}

}  // namespace

int main() {
  TestButton();
  TestArrow();
  TestEdges();
  TestLargerArea();
  return prvsly::test::Finish();
}
