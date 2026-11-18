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
 */
void Lay(Canvas &canvas, Point at, const kit::Picture &picture, Point from) {
  const std::uint32_t pixel =
      At(picture.pixels,
         (static_cast<std::size_t>(from.row) * static_cast<std::size_t>(picture.width)) + static_cast<std::size_t>(from.column));
  canvas.Blend(at, {.color = Color565(pixel), .coverage = static_cast<std::uint8_t>(pixel >> kit::kPictureAlphaShift)});
}

}  // namespace

const kit::Picture *PictureNamed(std::span<const NamedPicture> pictures, std::string_view name) {
  const auto found = std::ranges::find(pictures, name, &NamedPicture::name);
  return found != pictures.end() ? found->picture : nullptr;
}

const kit::Picture &BoardPicture(prvsly_board board) {
  switch (board) {
    case PRVSLY_BOARD_PI4:
      return kit::kBoardPi4;
    case PRVSLY_BOARD_CM4:
      return kit::kBoardCm4;
    case PRVSLY_BOARD_CM5:
      return kit::kBoardCm5;
    default:
      return kit::kBoardPi5;
  }
}

void DrawPicture(Canvas &canvas, Point top_left, const kit::Picture &picture) {
  if (!Drawable(picture)) {
    return;
  }
  for (int row = 0; row < picture.height; ++row) {
    for (int column = 0; column < picture.width; ++column) {
      Lay(canvas, {.column = top_left.column + column, .row = top_left.row + row}, picture, {.column = column, .row = row});
    }
  }
}

void DrawPart(Canvas &canvas, const Rect &box, const kit::Picture &picture, const Rect &part) {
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
          {.column = part.left + std::min(from_column, part.width - 1), .row = part.top + std::min(from_row, part.height - 1)});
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
