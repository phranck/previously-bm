/**
 * @file pictures.cpp
 * @brief The admin's pictures on a canvas: see `pictures.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/nextstep/pictures.hpp"

#include "core/memory/span_at.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace prvsly::nextstep {

namespace {

/// A pixel's middle, half a pixel in from its edges, where a picture drawn
/// pixelated is sampled.
constexpr float kPixelMiddle = 0.5F;

/**
 * @brief Whether a picture can be drawn: both sides from `1` up, and its
 *        pixels exactly `width` times `height`.
 * @param picture The picture.
 * @return `true` for one that can.
 */
bool Drawable(const kit::Picture &picture) {
  return picture.width >= 1 && picture.height >= 1 &&
         picture.pixels.size() == static_cast<std::size_t>(picture.width) * static_cast<std::size_t>(picture.height);
}

/**
 * @brief Lays one pixel of a picture on a canvas, covering by its opacity.
 * @param canvas Where.
 * @param at The canvas's pixel.
 * @param picture The picture, drawable.
 * @param from The picture's pixel, inside it.
 * @param opacity How much of the picture shows, `0` to `kFullCoverage`.
 */
void Lay(Canvas &canvas, Point at, const kit::Picture &picture, Point from, std::uint8_t opacity) {
  const std::uint32_t pixel =
      At(picture.pixels,
         (static_cast<std::size_t>(from.row) * static_cast<std::size_t>(picture.width)) + static_cast<std::size_t>(from.column));
  const unsigned own = pixel >> kit::kPictureAlphaShift;
  // The pixel's own opacity times the picture's, rounded to the nearest of
  // the 256 a byte holds.
  const unsigned coverage = ((own * opacity) + (kFullCoverage / 2U)) / kFullCoverage;
  canvas.Blend(at, {.color = Color565(pixel), .coverage = static_cast<std::uint8_t>(coverage)});
}

}  // namespace

const kit::Picture *PictureNamed(std::span<const NamedPicture> pictures, std::string_view name) {
  const auto found = std::ranges::find(pictures, name, &NamedPicture::name);
  return found != pictures.end() ? found->picture : nullptr;
}

const kit::Picture &BoardPicture(prvsly_board board, BoardSize size) {
  const bool boot = size == BoardSize::Boot;
  switch (board) {
    case PRVSLY_BOARD_PI4:
      return boot ? kit::kBoardPi4X2 : kit::kBoardPi4;
    case PRVSLY_BOARD_CM4:
      return boot ? kit::kBoardCm4X2 : kit::kBoardCm4;
    case PRVSLY_BOARD_CM5:
      return boot ? kit::kBoardCm5X2 : kit::kBoardCm5;
    default:
      return boot ? kit::kBoardPi5X2 : kit::kBoardPi5;
  }
}

void DrawPicture(Canvas &canvas, Point top_left, const kit::Picture &picture, std::uint8_t opacity) {
  if (!Drawable(picture)) {
    return;
  }
  for (int row = 0; row < picture.height; ++row) {
    for (int column = 0; column < picture.width; ++column) {
      Lay(canvas, {.column = top_left.column + column, .row = top_left.row + row}, picture, {.column = column, .row = row},
          opacity);
    }
  }
}

void DrawPart(Canvas &canvas, const Rect &box, const kit::Picture &picture, const Rect &part, std::uint8_t opacity) {
  if (!Drawable(picture) || box.width < 1 || box.height < 1 || part.width < 1 || part.height < 1 || part.left < 0 ||
      part.top < 0 || part.width > picture.width - part.left || part.height > picture.height - part.top) {
    return;
  }
  const auto part_width = static_cast<float>(part.width);
  const auto part_height = static_cast<float>(part.height);
  for (int row = 0; row < box.height; ++row) {
    const auto from_row = static_cast<int>((static_cast<float>(row) + kPixelMiddle) * part_height / static_cast<float>(box.height));
    for (int column = 0; column < box.width; ++column) {
      const auto from_column =
          static_cast<int>((static_cast<float>(column) + kPixelMiddle) * part_width / static_cast<float>(box.width));
      Lay(canvas, {.column = box.left + column, .row = box.top + row}, picture,
          {.column = part.left + std::min(from_column, part.width - 1), .row = part.top + std::min(from_row, part.height - 1)},
          opacity);
    }
  }
}

void DrawArt(Canvas &canvas, const Rect &box, const kit::Picture &picture) {
  if (!Drawable(picture) || box.width < 1 || box.height < 1) {
    return;
  }
  const auto picture_width = static_cast<float>(picture.width);
  const auto picture_height = static_cast<float>(picture.height);
  const float scale = std::min(static_cast<float>(box.width) / picture_width, static_cast<float>(box.height) / picture_height);
  const float left = static_cast<float>(box.left) + ((static_cast<float>(box.width) - (picture_width * scale)) / static_cast<float>(kSides));
  const float top = static_cast<float>(box.top) + ((static_cast<float>(box.height) - (picture_height * scale)) / static_cast<float>(kSides));
  const Rect drawn{.left = static_cast<int>(std::lround(left)),
                   .top = static_cast<int>(std::lround(top)),
                   .width = static_cast<int>(std::lround(left + (picture_width * scale))) - static_cast<int>(std::lround(left)),
                   .height = static_cast<int>(std::lround(top + (picture_height * scale))) - static_cast<int>(std::lround(top))};
  DrawPart(canvas, drawn, picture, {.left = 0, .top = 0, .width = picture.width, .height = picture.height});
}

}  // namespace prvsly::nextstep
