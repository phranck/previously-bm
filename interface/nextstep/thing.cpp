/**
 * @file thing.cpp
 * @brief One thing on a shelf: see `thing.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/nextstep/thing.hpp"

#include "interface/nextstep/pictures.hpp"
#include "interface/nextstep/text.hpp"

#include "prvsly_kit_tokens.hpp"

#include <cmath>
#include <cstdint>

namespace prvsly::nextstep {

namespace {

/// A name's line as a share of its text's size: `1.3`, `nx-thing .name`'s
/// `line-height` in the kit, which writes it as a number rather than a token.
constexpr float kNameLineShare = 1.3F;
/// The samples taken across a pixel, and as many down, to find how much of
/// it a rounded corner covers: `16`, which puts the share within a sample's
/// `1 / 256` of the corner's area, finer than an RGB565 channel's step.
constexpr int kCornerSamples = 16;
/// Where in its pixel a sample lies: `0.5`, its middle.
constexpr float kSampleMiddle = 0.5F;

/** @brief Which corners of a half of the mark are rounded. */
struct Rounding {
  bool top = false;     ///< Its two top corners; `false` by default.
  bool bottom = false;  ///< Its two bottom corners; `false` by default.
};

/**
 * @brief How much of a pixel lies inside a circle of the mark's radius, as
 *        WebKit smooths a rounded corner by its share of the pixel.
 * @param pixel The pixel.
 * @param column The circle's middle's column, at a pixel's edge.
 * @param row Its row, likewise.
 * @return The share, `0` for none to `kFullCoverage` for all of it.
 */
std::uint8_t CornerCoverage(Point pixel, int column, int row) {
  const auto radius = static_cast<float>(kit::kHiliteRadius);
  int inside = 0;
  for (int down = 0; down < kCornerSamples; ++down) {
    for (int across = 0; across < kCornerSamples; ++across) {
      const float away_across = static_cast<float>(pixel.column - column) + ((static_cast<float>(across) + kSampleMiddle) / kCornerSamples);
      const float away_down = static_cast<float>(pixel.row - row) + ((static_cast<float>(down) + kSampleMiddle) / kCornerSamples);
      if ((away_across * away_across) + (away_down * away_down) <= radius * radius) {
        ++inside;
      }
    }
  }
  constexpr int kSamples = kCornerSamples * kCornerSamples;
  return static_cast<std::uint8_t>(((inside * kFullCoverage) + (kSamples / 2)) / kSamples);
}

/**
 * @brief Fills one half of the mark: a box, the corners asked for rounded.
 * @param canvas Where.
 * @param box The half, at least two radii wide and tall.
 * @param rounding Which corners are rounded.
 * @param color The mark's pixel, RGB565.
 */
void FillHalf(Canvas &canvas, const Rect &box, Rounding rounding, std::uint16_t color) {
  const int radius = kit::kHiliteRadius;
  const int right = box.left + box.width;
  const int bottom = box.top + box.height;
  for (int row = box.top; row < bottom; ++row) {
    const bool top_band = row < box.top + radius;
    const bool bottom_band = row >= bottom - radius;
    for (int column = box.left; column < right; ++column) {
      const bool left_band = column < box.left + radius;
      const bool right_band = column >= right - radius;
      const bool rounded = (top_band && rounding.top) || (bottom_band && rounding.bottom);
      if (!rounded || !(left_band || right_band)) {
        canvas.Set({.column = column, .row = row}, color);
        continue;
      }
      // The corner's circle has its middle a radius in from both edges.
      const int middle_column = left_band ? box.left + radius : right - radius;
      const int middle_row = top_band ? box.top + radius : bottom - radius;
      canvas.Blend({.column = column, .row = row},
                   {.color = color, .coverage = CornerCoverage({.column = column, .row = row}, middle_column, middle_row)});
    }
  }
}

/**
 * @brief Fills the two crooks where the slot meets the wider name: a square
 *        of the radius either side of the slot's foot, all but a disc of the
 *        radius round its outer top corner, each pixel by its middle.
 * @param canvas Where.
 * @param slot The slot.
 * @param color The mark's pixel, RGB565.
 */
void FillCrooks(Canvas &canvas, const Rect &slot, std::uint16_t color) {
  const int radius = kit::kHiliteRadius;
  const int foot = slot.top + slot.height;
  const int right = slot.left + slot.width;
  const auto beyond = [](int column, int row, int middle_column, int middle_row) {
    const float across = static_cast<float>(column - middle_column) + kSampleMiddle;
    const float down = static_cast<float>(row - middle_row) + kSampleMiddle;
    return (across * across) + (down * down) > static_cast<float>(kit::kHiliteRadius * kit::kHiliteRadius);
  };
  for (int row = foot - radius; row < foot; ++row) {
    for (int step = 0; step < radius; ++step) {
      const int left_column = slot.left - radius + step;
      if (beyond(left_column, row, slot.left - radius, foot - radius)) {
        canvas.Set({.column = left_column, .row = row}, color);
      }
      const int right_column = right + step;
      if (beyond(right_column, row, right + radius, foot - radius)) {
        canvas.Set({.column = right_column, .row = row}, color);
      }
    }
  }
}

}  // namespace

void DrawThing(Canvas &canvas, const ThingPlace &place, const Thing &thing) {
  const Rect &slot = place.slot;
  const Rect &name = place.name;
  if (thing.chosen) {
    const std::uint16_t white = Color565(kit::kWhite);
    FillHalf(canvas, slot, {.top = true}, white);
    FillHalf(canvas, name, {.top = true, .bottom = true}, white);
    FillCrooks(canvas, slot, white);
  }
  if (thing.picture != nullptr) {
    // In the middle of the slot below its air, as `place-items: center` puts it.
    DrawPicture(canvas,
                {.column = slot.left + ((slot.width - kit::kIcon) / kSides),
                 .row = slot.top + kit::kSlotTop + ((slot.height - kit::kSlotTop - kit::kIcon) / kSides)},
                *thing.picture);
  }
  const TextStyle style{};
  const float width = TextWidth(thing.name, style);
  // `BaselineRow()` takes a line of whole pixels: the name's, of a fraction,
  // stands as one of `kit::kLine` would with its top moved by half the
  // difference, since the leading splits evenly above and below.
  const float line = kNameLineShare * static_cast<float>(kit::kTextSize);
  const float top = static_cast<float>(name.top + kit::kNameAir) + ((line - static_cast<float>(kit::kLine)) / kSides);
  DrawText(canvas,
           {.column = static_cast<float>(name.left) + ((static_cast<float>(name.width) - width) / kSides),
            .row = BaselineRow({.top = top, .height = kit::kLine}, style)},
           thing.name, style);
}

}  // namespace prvsly::nextstep
