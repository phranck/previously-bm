/**
 * @file boot_picture.cpp
 * @brief One frame of the boot screen drawn: see `boot_picture.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/boot/boot_picture.hpp"

#include "core/boot/boot_trail.hpp"
#include "interface/nextstep/pictures.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace prvsly::boot {

namespace {

/// The black the boot screen stands on, RGB565.
constexpr std::uint16_t kBlack = 0;
/// The board-height divisor for the boot picture's upward shift: `4`.
constexpr int kBoardLiftDivisor = 4;

/**
 * @brief How much of a picture shows, as the drawing takes it.
 * @param shown `0` to `1`; outside, the nearer end.
 * @return `0` to `nextstep::kFullCoverage`, rounded to the nearest.
 */
std::uint8_t OpacityOf(double shown) {
  return static_cast<std::uint8_t>(std::lround(std::clamp(shown, 0.0, 1.0) * nextstep::kFullCoverage));
}

/**
 * @brief The column that centers something on the canvas.
 * @param canvas_width The canvas's columns.
 * @param width The thing's columns.
 * @return The column, half a column rounding up.
 */
int Centered(int canvas_width, int width) {
  return static_cast<int>(std::lround((static_cast<double>(canvas_width) - static_cast<double>(width)) / nextstep::kSides));
}

}  // namespace

int BoardTop(int canvas_height, int board_height) {
  return Centered(canvas_height, board_height) - (board_height / kBoardLiftDivisor);
}

void DrawFrame(nextstep::Canvas &canvas, const Scene &scene, const Frame &frame) {
  canvas.Fill({.left = 0, .top = 0, .width = canvas.Width(), .height = canvas.Height()}, kBlack);
  if (scene.board == nullptr) {
    return;
  }
  const kit::Picture &board = *scene.board;
  const int top = BoardTop(canvas.Height(), board.height);
  // The streaks are the trail's left half, which shows beside the board,
  // squeezed into the columns before the board's first.
  if (scene.trail != nullptr && frame.streak > 0 && scene.trail->width == kTrailWidths * board.width &&
      scene.trail->height == board.height) {
    nextstep::DrawPart(canvas, {.left = frame.board_left - frame.streak, .top = top, .width = frame.streak, .height = board.height},
                       *scene.trail, {.left = 0, .top = 0, .width = board.width, .height = board.height});
  }
  nextstep::DrawPicture(canvas, {.column = frame.board_left, .row = top}, board, OpacityOf(frame.board_shown));
  if (scene.wordmark != nullptr) {
    nextstep::DrawPicture(canvas,
                          {.column = Centered(canvas.Width(), scene.wordmark->width), .row = top + board.height + kWordmarkGap},
                          *scene.wordmark, OpacityOf(frame.wordmark_shown));
  }
}

}  // namespace prvsly::boot
