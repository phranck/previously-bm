//
// menu_area_test.cpp
//
// Tests how large the Control Board's picture is on a display
// (interface/f12/menu_area.hpp): the scale is the display's rows over 600,
// at least 1, the picture's sides stay from 800 by 600 to 1120 by 832, the
// Pi shows a picture of that size at exactly that scale, and the questions
// stand centered across and a tenth of the height from the top.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/f12/menu_area.hpp"

#include "core/picture/view_layout.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <string>

namespace {

namespace f12 = prvsly::f12;
using prvsly::test::Check;

constexpr const char *kName = "control board area";

/** @brief One row of issue #129's table: a display, its scale, its area. */
struct Row {
  f12::MenuSize display;  ///< The display's size.
  int scale = 0;          ///< The scale it takes.
  f12::MenuSize area;     ///< The menu's picture's size on it.
};

/// The table the scale and the area were decided on, with no display and the
/// desktop simulator's beside it.
constexpr std::array kRows{
    Row{.display = {.width = 0, .height = 0}, .scale = 1, .area = {.width = 800, .height = 600}},
    Row{.display = {.width = 1024, .height = 600}, .scale = 1, .area = {.width = 1024, .height = 600}},
    Row{.display = {.width = 1280, .height = 720}, .scale = 1, .area = {.width = 1120, .height = 720}},
    Row{.display = {.width = 1920, .height = 1080}, .scale = 1, .area = {.width = 1120, .height = 832}},
    Row{.display = {.width = 2560, .height = 1440}, .scale = 2, .area = {.width = 1120, .height = 720}},
    Row{.display = {.width = 3840, .height = 2160}, .scale = 3, .area = {.width = 1120, .height = 720}},
    Row{.display = {.width = 5120, .height = 2880}, .scale = 4, .area = {.width = 1120, .height = 720}},
    Row{.display = {.width = 640, .height = 480}, .scale = 1, .area = {.width = 800, .height = 600}},
};

/**
 * @brief A size as text, for a check's message.
 * @param size The size.
 * @return Its width, `x`, and its height.
 */
std::string Text(f12::MenuSize size) { return std::to_string(size.width) + "x" + std::to_string(size.height); }

void TestTable() {
  for (const Row &row : kRows) {
    const f12::MenuSize area = f12::MenuArea(row.display);
    Check(f12::MenuScale(row.display) == row.scale && area.width == row.area.width && area.height == row.area.height, kName,
          (Text(row.display) + " takes scale " + std::to_string(row.scale) + " and the area " + Text(row.area)).c_str());
  }
}

void TestShownAtTheScale() {
  for (const Row &row : kRows) {
    if (row.display.height < f12::kPictureHeight) {
      continue;  // A display smaller than the mockup shows it shrunk, at no whole multiple.
    }
    const f12::MenuSize area = f12::MenuArea(row.display);
    const av::Bordered bordered = av::BorderPicture({.width = static_cast<unsigned>(row.display.width), .height = static_cast<unsigned>(row.display.height)},
                                                    {.width = static_cast<unsigned>(area.width), .height = static_cast<unsigned>(area.height)});
    const unsigned shown = static_cast<unsigned>(row.display.height) / bordered.size.height;
    Check(shown == static_cast<unsigned>(row.scale), kName, (Text(row.display) + " shows the menu at its scale, sharp").c_str());
  }
}

void TestAttention() {
  const prvsly::nextstep::Point mockup = f12::AttentionOffset({.width = f12::kPictureWidth, .height = f12::kPictureHeight});
  Check(mockup.column == 0 && mockup.row == 0, kName, "in the mockup's size a question stands where the mockup puts it");
  const prvsly::nextstep::Point wide = f12::AttentionOffset({.width = 1120, .height = 720});
  Check(wide.column == 160 && wide.row == 12, kName, "in 1120 by 720 it moves 160 right and 12 down, centered and at a tenth");
  const prvsly::nextstep::Point tall = f12::AttentionOffset({.width = 1120, .height = 832});
  Check(tall.column == 160 && tall.row == 23, kName, "in 1120 by 832 it moves 160 right and 23 down");
  const prvsly::nextstep::Point small = f12::AttentionOffset({.width = 1024, .height = 600});
  Check(small.column == 112 && small.row == 0, kName, "in 1024 by 600 only across");
}

}  // namespace

int main() {
  TestTable();
  TestShownAtTheScale();
  TestAttention();
  return prvsly::test::Finish();
}
