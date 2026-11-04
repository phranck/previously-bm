/**
 * @file test_screen.hpp
 * @brief A screen the tests of `interface/nextstep/`, and of what draws with
 *        it, draw on and read back.
 *
 * Each test draws one part on a screen of one color and reads where its
 * pixels went: one pixel, the rows and columns that differ from a color, or
 * whether a picture lies somewhere pixel for pixel. Only the tests include
 * it, the notifications' picture test of `interface/f12/` among them.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_NEXTSTEP_TEST_SCREEN_HPP_
#define PRVSLY_INTERFACE_NEXTSTEP_TEST_SCREEN_HPP_

#include "interface/nextstep/canvas.hpp"

#include "prvsly_kit_pictures.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace prvsly::nextstep::testing {

/** @brief Where a rectangle's pixels differ from a color. */
struct Ink {
  int top = 0;         ///< The first such row; past the screen's last without any.
  int bottom = -1;     ///< The last such row; `-1` without any.
  int left = 0;        ///< The first such column; past the screen's last without any.
  int right = -1;      ///< The last such column; `-1` without any.
  bool other = false;  ///< Whether any of them is neither the color nor the ink's own; `false` by default.
};

/**
 * @brief A screen of one color, a canvas over it, and ways to read it back.
 * @tparam kWidth Its columns, from `1` up.
 * @tparam kHeight Its rows, from `1` up.
 */
template <int kWidth, int kHeight>
struct TestScreen {
  static_assert(kWidth > 0 && kHeight > 0, "a screen has pixels");

  std::array<std::uint16_t, static_cast<std::size_t>(kWidth) * kHeight> pixels{};  ///< Its pixels, row after row.
  Canvas canvas{pixels, {.width = kWidth, .height = kHeight, .pitch = kWidth}};  ///< A canvas over them.

  /**
   * @brief A screen all of one color.
   * @param color The color, `0xRRGGBB`.
   */
  explicit TestScreen(std::uint32_t color) { std::ranges::fill(pixels, Color565(color)); }

  TestScreen(const TestScreen &) = delete;             ///< Its canvas points at its own pixels.
  TestScreen &operator=(const TestScreen &) = delete;  ///< Likewise.
  TestScreen(TestScreen &&) = delete;                  ///< Likewise.
  TestScreen &operator=(TestScreen &&) = delete;       ///< Likewise.
  ~TestScreen() = default;                             ///< Nothing to release.

  /**
   * @brief One pixel.
   * @param column Its column, from `0` to `kWidth` less one.
   * @param row Its row, from `0` to `kHeight` less one.
   * @return It, RGB565.
   */
  [[nodiscard]] std::uint16_t At(int column, int row) const {
    return pixels.at((static_cast<std::size_t>(row) * kWidth) + static_cast<std::size_t>(column));
  }

  /**
   * @brief Finds where a rectangle's pixels differ from a color.
   * @param area The rectangle, inside the screen.
   * @param face The color that isn't ink, RGB565.
   * @param ink The ink's own color, RGB565; a pixel of neither is smoothed
   *        or of another color, and sets `Ink::other`.
   * @return Where they are.
   */
  [[nodiscard]] Ink InkIn(const Rect &area, std::uint16_t face, std::uint16_t ink) const {
    Ink found{.top = kHeight, .left = kWidth};
    for (int row = area.top; row < area.top + area.height; ++row) {
      for (int column = area.left; column < area.left + area.width; ++column) {
        const std::uint16_t pixel = At(column, row);
        if (pixel != face) {
          found = {.top = std::min(found.top, row), .bottom = std::max(found.bottom, row),
                   .left = std::min(found.left, column), .right = std::max(found.right, column),
                   .other = found.other || pixel != ink};
        }
      }
    }
    return found;
  }

  /**
   * @brief Whether an opaque picture lies at a place, pixel for pixel.
   * @param picture The picture.
   * @param top_left Where its top left pixel should be, inside the screen
   *        with the whole picture.
   * @return Whether every pixel is the picture's.
   */
  [[nodiscard]] bool Holds(const kit::Picture &picture, Point top_left) const {
    for (int down = 0; down < picture.height; ++down) {
      for (int across = 0; across < picture.width; ++across) {
        const std::uint32_t pixel = picture.pixels[(static_cast<std::size_t>(down) * static_cast<std::size_t>(picture.width)) +
                                                   static_cast<std::size_t>(across)];
        if (At(top_left.column + across, top_left.row + down) != Color565(pixel)) {
          return false;
        }
      }
    }
    return true;
  }
};

}  // namespace prvsly::nextstep::testing

#endif  // PRVSLY_INTERFACE_NEXTSTEP_TEST_SCREEN_HPP_
