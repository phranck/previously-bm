/**
 * @file boot_picture.cpp
 * @brief The boot screen drawn: see `boot_picture.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/boot/boot_picture.hpp"

#include "core/memory/span_at.hpp"
#include "core/picture/dither.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace prvsly::boot {

namespace {

/// The largest fine channel: `0xFFFF`, the largest a channel holds.
constexpr std::int64_t kFineTop = std::numeric_limits<std::uint16_t>::max();
/// How much of a part shows as a whole number: `65536`, one past
/// `kFineTop`, is all of it.
constexpr std::int64_t kShownWhole = kFineTop + 1;

/**
 * @brief A pixel of a part laid over the gradient.
 * @param under The gradient's color there.
 * @param over The part's pixel, premultiplied.
 * @param shown How much of the part shows, `0` to `kShownWhole`.
 * @return The color, channel by channel: the gradient's where nothing of the
 *         part shows, the part over it in the share it covers where all of
 *         it shows, and a straight blend of the two between.
 */
av::FineColor Laid(const av::FineColor &under, const av::FinePixel &over, std::int64_t shown) {
  /// One channel, picked by its field in a color.
  const auto channel = [&under, &over, shown](std::uint16_t av::FineColor::*field) {
    const std::int64_t base = under.*field;
    const std::int64_t change = std::int64_t{over.color.*field} - ((base * over.alpha) / std::int64_t{av::kFineFull});
    return static_cast<std::uint16_t>(std::clamp<std::int64_t>(base + ((change * shown) / kShownWhole), 0, kFineTop));
  };
  return {.red = channel(&av::FineColor::red), .green = channel(&av::FineColor::green), .blue = channel(&av::FineColor::blue)};
}

/**
 * @brief How many pixels a box holds.
 * @param box The box.
 * @return Its width times its height; `0` for a side below `1`.
 */
std::size_t PixelsOf(const Box &box) {
  if (box.width < 1 || box.height < 1) {
    return 0;
  }
  return static_cast<std::size_t>(box.width) * static_cast<std::size_t>(box.height);
}

}  // namespace

void DrawBackdrop(nextstep::Canvas &canvas, const Backdrop &backdrop) {
  for (int row = 0; row < canvas.Height(); ++row) {
    for (int column = 0; column < canvas.Width(); ++column) {
      const av::Place place{.column = column, .row = row};
      canvas.Set({.column = column, .row = row}, av::Dithered565(backdrop.At(place), place));
    }
  }
}

void BackdropUnder(const Backdrop &backdrop, const Box &box, std::span<av::FineColor> under) {
  if (PixelsOf(box) == 0 || under.size() != PixelsOf(box)) {
    return;
  }
  std::size_t at = 0;
  for (int row = box.top; row < box.top + box.height; ++row) {
    for (int column = box.left; column < box.left + box.width; ++column) {
      At(under, at++) = backdrop.At({.column = column, .row = row});
    }
  }
}

void DrawPart(nextstep::Canvas &canvas, const Part &part, double shown) {
  const Box &box = part.box;
  const std::size_t pixels = PixelsOf(box);
  if (pixels == 0 || part.pixels.size() != pixels || part.under.size() != pixels) {
    return;
  }
  const std::int64_t share = std::lround(std::clamp(shown, 0.0, 1.0) * static_cast<double>(kShownWhole));
  const int first_row = std::max(0, box.top);
  const int end_row = std::min(canvas.Height(), box.top + box.height);
  const int first_column = std::max(0, box.left);
  const int end_column = std::min(canvas.Width(), box.left + box.width);
  for (int row = first_row; row < end_row; ++row) {
    const std::size_t row_start = static_cast<std::size_t>(row - box.top) * static_cast<std::size_t>(box.width);
    for (int column = first_column; column < end_column; ++column) {
      const std::size_t at = row_start + static_cast<std::size_t>(column - box.left);
      canvas.Set({.column = column, .row = row},
                 av::Dithered565(Laid(At(part.under, at), At(part.pixels, at), share), {.column = column, .row = row}));
    }
  }
}

}  // namespace prvsly::boot
