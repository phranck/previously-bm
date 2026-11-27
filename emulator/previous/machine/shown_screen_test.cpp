/**
 * @file shown_screen_test.cpp
 * @brief Tests which of the pictures a test waits for a picture shows
 *        (`shown_screen.hpp`): the Workspace by its title bar at the top
 *        left alone, the Power panel by its title anywhere, the panel
 *        before the Workspace, and neither for every other picture.
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/shown_screen.hpp"

#include "core/next/next_screen.hpp"
#include "core/picture/find_part.hpp"
#include "core/testing/check.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

using prvsly::Rgb565Area;
using prvsly::machine::ScreenOf;
using prvsly::machine::ScreenParts;
using prvsly::next::Screen;
using prvsly::test::Check;

/// What the tests report as: `"shown screen"`.
constexpr const char *kName = "shown screen";
/// The picture's columns in these tests: `40`.
constexpr int kWidth = 40;
/// Its rows: `30`.
constexpr int kHeight = 30;
/// The picture's pixels a row: `48`, wider than it, as a frame buffer's pitch is.
constexpr std::size_t kPitch = 48;
/// The picture's ground: `0x8410`, a gray that neither part holds.
constexpr std::uint16_t kGround = 0x8410;
/// The columns of the tests' Workspace title bar: `6`.
constexpr int kTitleBarWidth = 6;
/// Its rows: `3`.
constexpr int kTitleBarHeight = 3;
/// Its first pixel's color: `0x1000`; each next pixel's is one more.
constexpr std::uint16_t kTitleBarColor = 0x1000;
/// The columns of the tests' Power panel title: `5`.
constexpr int kPanelTitleWidth = 5;
/// Its rows: `4`.
constexpr int kPanelTitleHeight = 4;
/// Its first pixel's color: `0x2000`; each next pixel's is one more.
constexpr std::uint16_t kPanelTitleColor = 0x2000;
/// A column away from the picture's edges, where a part is drawn in the middle: `11`.
constexpr int kMiddleColumn = 11;
/// A row away from them: `7`.
constexpr int kMiddleRow = 7;

/** @brief One part's pixels with its size. */
struct Part {
  std::vector<std::uint16_t> pixels{};  ///< Its pixels, row by row; none by default.
  int width = 0;                        ///< Its columns; `0` by default.
  int height = 0;                       ///< Its rows; `0` by default.

  /**
   * @brief The part as an area.
   * @return Its pixels, the rows `width` apart.
   */
  [[nodiscard]] Rgb565Area Area() const {
    return {.pixels = pixels, .pitch = static_cast<std::size_t>(width), .width = width, .height = height};
  }
};

/**
 * @brief A part whose every pixel has a color of its own.
 * @param width Its columns.
 * @param height Its rows.
 * @param first Its first pixel's color; each next pixel's is one more.
 * @return The part.
 */
Part MakePart(int width, int height, std::uint16_t first) {
  Part part{.pixels = std::vector<std::uint16_t>(static_cast<std::size_t>(width) * static_cast<std::size_t>(height)),
            .width = width,
            .height = height};
  std::uint16_t color = first;
  for (std::uint16_t &pixel : part.pixels) {
    pixel = color++;
  }
  return part;
}

/**
 * @brief A picture of the ground alone.
 * @return `kPitch` pixels a row, `kHeight` rows.
 */
std::vector<std::uint16_t> Ground() { return std::vector<std::uint16_t>(kPitch * kHeight, kGround); }

/**
 * @brief Draws a part into a picture.
 * @param picture The picture, `kPitch` pixels a row.
 * @param part The part.
 * @param column Where its left column goes.
 * @param row Where its top row goes.
 */
void Paste(std::vector<std::uint16_t> &picture, const Part &part, int column, int row) {
  for (int down = 0; down < part.height; ++down) {
    for (int across = 0; across < part.width; ++across) {
      picture.at((static_cast<std::size_t>(row + down) * kPitch) + static_cast<std::size_t>(column + across)) =
          part.pixels.at((static_cast<std::size_t>(down) * static_cast<std::size_t>(part.width)) + static_cast<std::size_t>(across));
    }
  }
}

/**
 * @brief A picture as an area of `kWidth` by `kHeight`.
 * @param picture The picture, `kPitch` pixels a row.
 * @return The area.
 */
Rgb565Area AreaOf(const std::vector<std::uint16_t> &picture) {
  return {.pixels = picture, .pitch = kPitch, .width = kWidth, .height = kHeight};
}

/**
 * @brief The Workspace is the title bar at the top left, pixel for pixel, and nowhere else.
 * @param title_bar The tests' Workspace title bar.
 * @param parts The parts `ScreenOf()` is given: @p title_bar and the tests' Power panel title.
 */
void TestWorkspace(const Part &title_bar, const ScreenParts &parts) {
  std::vector<std::uint16_t> picture = Ground();
  Check(ScreenOf(AreaOf(picture), parts) == Screen::Other, kName, "a picture with neither part is another picture");
  Paste(picture, title_bar, 0, 0);
  Check(ScreenOf(AreaOf(picture), parts) == Screen::Workspace, kName, "the title bar at the top left is the Workspace");
  picture.at((static_cast<std::size_t>(kTitleBarHeight - 1) * kPitch) + static_cast<std::size_t>(kTitleBarWidth - 1)) ^= 0x0001U;
  Check(ScreenOf(AreaOf(picture), parts) == Screen::Other, kName, "a title bar one pixel off is not");
  std::vector<std::uint16_t> moved = Ground();
  Paste(moved, title_bar, kMiddleColumn, kMiddleRow);
  Check(ScreenOf(AreaOf(moved), parts) == Screen::Other, kName, "a title bar away from the top left is not the Workspace");
}

/**
 * @brief The Power panel is its title wherever it stands, also in front of the Workspace.
 * @param title_bar The tests' Workspace title bar.
 * @param panel_title The tests' Power panel title.
 * @param parts The parts `ScreenOf()` is given: both of them.
 */
void TestPowerPanel(const Part &title_bar, const Part &panel_title, const ScreenParts &parts) {
  std::vector<std::uint16_t> picture = Ground();
  Paste(picture, panel_title, kMiddleColumn, kMiddleRow);
  Check(ScreenOf(AreaOf(picture), parts) == Screen::PowerPanel, kName, "the panel's title in the middle is the Power panel");
  std::vector<std::uint16_t> corner = Ground();
  Paste(corner, panel_title, kWidth - kPanelTitleWidth, kHeight - kPanelTitleHeight);
  Check(ScreenOf(AreaOf(corner), parts) == Screen::PowerPanel, kName, "and so is it in the bottom right corner");
  Paste(picture, title_bar, 0, 0);
  Check(ScreenOf(AreaOf(picture), parts) == Screen::PowerPanel, kName,
        "a picture with both parts is the Power panel, as NeXTSTEP 2.2 keeps the Workspace menu beside it");
}

/**
 * @brief A picture or a part that cannot be read is neither.
 * @param title_bar The tests' Workspace title bar.
 * @param parts The parts `ScreenOf()` is given: @p title_bar and the tests' Power panel title.
 */
void TestEmpty(const Part &title_bar, const ScreenParts &parts) {
  Check(ScreenOf({}, parts) == Screen::Other, kName, "an empty picture is another picture");
  std::vector<std::uint16_t> picture = Ground();
  Paste(picture, title_bar, 0, 0);
  Check(ScreenOf(AreaOf(picture), {}) == Screen::Other, kName, "and so is any picture while no part is given");
  const Rgb565Area narrow{.pixels = picture, .pitch = kPitch, .width = kTitleBarWidth - 1, .height = kHeight};
  Check(ScreenOf(narrow, parts) == Screen::Other, kName, "a picture narrower than the title bar is not the Workspace");
}

}  // namespace

/**
 * @brief Runs every test of the shown screen.
 * @return The check framework's result.
 */
int main() {
  const Part title_bar = MakePart(kTitleBarWidth, kTitleBarHeight, kTitleBarColor);
  const Part panel_title = MakePart(kPanelTitleWidth, kPanelTitleHeight, kPanelTitleColor);
  const ScreenParts parts{.workspace_title = title_bar.Area(), .power_panel_title = panel_title.Area()};
  TestWorkspace(title_bar, parts);
  TestPowerPanel(title_bar, panel_title, parts);
  TestEmpty(title_bar, parts);
  return prvsly::test::Finish();
}
