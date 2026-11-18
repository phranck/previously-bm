/**
 * @file resample.cpp
 * @brief A picture resized with a tent filter: see `resample.hpp`.
 *
 * The picture is resized across first, into a step of the result's columns
 * and the source's rows, and then down.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/picture/resample.hpp"

#include "core/memory/heap_array.hpp"
#include "core/memory/span_at.hpp"
#include "core/picture/rgb565.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

namespace av {

namespace {

/// Where a pixel's opacity starts in `0xAARRGGBB`: bit `24`.
constexpr unsigned kArgbAlphaShift = 24;
/// One channel of `0xAARRGGBB`, in its low bits: `0xFF`.
constexpr std::uint32_t kByteMask = 0xFFU;
/// A byte's largest value as a real number: `255`.
constexpr double kByteMax = 255.0;
/// Fine units per whole byte value: `256` (`kFineBits`).
constexpr double kFineUnit = static_cast<double>(std::uint32_t{1} << kFineBits);
/// Half a pixel: `0.5`, from a pixel's edge to its middle.
constexpr double kHalfPixel = 0.5;
/// The narrowest tent, in source pixels either side of its middle: `1`.
constexpr double kNarrowestTent = 1.0;

/** @brief A pixel being weighed: its channels premultiplied, `0` to `255`. */
struct Weighed {
  double red = 0.0;    ///< Red times opacity; `0` by default.
  double green = 0.0;  ///< Green times opacity; `0` by default.
  double blue = 0.0;   ///< Blue times opacity; `0` by default.
  double alpha = 0.0;  ///< Opacity; `0` by default.
};

/**
 * @brief A source pixel premultiplied.
 * @param argb The pixel, `0xAARRGGBB`, not premultiplied.
 * @return Its channels, each times its opacity over `255`.
 */
Weighed Premultiplied(std::uint32_t argb) {
  const auto channel = [argb](unsigned shift) { return static_cast<double>((argb >> shift) & kByteMask); };
  const double alpha = channel(kArgbAlphaShift);
  const double share = alpha / kByteMax;
  return {.red = channel(rgb565::kArgbRedShift) * share,
          .green = channel(rgb565::kArgbGreenShift) * share,
          .blue = channel(0) * share,
          .alpha = alpha};
}

/** @brief The tent one result pixel weighs the source with, along one
 *         direction. */
struct Tent {
  double center = 0.0;             ///< Where its middle falls, in source pixels; `0` by default.
  double radius = kNarrowestTent;  ///< How far it reaches either side, from `kNarrowestTent` up, its default.
};

/** @brief One direction of a resize, across or down. */
struct Direction {
  int from_size = 1;  ///< The source's pixels along it, from `1` up; `1` by default.
  int to_size = 1;    ///< The result's, from `1` up; `1` by default.
};

/**
 * @brief The tent one result pixel takes along one direction.
 * @param direction The direction.
 * @param index The result pixel, `0` to its `to_size` less one.
 * @return Its tent: its middle over the place the pixel covers, and one
 *         source pixel wide or as wide as the source pixels it covers.
 */
Tent TentOf(Direction direction, int index) {
  const double scale = static_cast<double>(direction.from_size) / static_cast<double>(direction.to_size);
  return {.center = ((static_cast<double>(index) + kHalfPixel) * scale) - kHalfPixel, .radius = std::max(kNarrowestTent, scale)};
}

/**
 * @brief Weighs the source pixels under a tent along one direction.
 * @param from_size The pixels in that direction, from `1` up; a pixel past
 *        either end counts as the one at that end.
 * @param tent The tent.
 * @param pixel The pixel at an index, `0` to @p from_size less one.
 * @return The tent's mean.
 */
template <typename Pixel>
Weighed UnderTent(int from_size, const Tent &tent, Pixel pixel) {
  Weighed sum;
  double weights = 0.0;
  const auto first = static_cast<int>(std::ceil(tent.center - tent.radius));
  const auto last = static_cast<int>(std::floor(tent.center + tent.radius));
  for (int index = first; index <= last; ++index) {
    const double weight = 1.0 - (std::fabs(static_cast<double>(index) - tent.center) / tent.radius);
    if (weight <= 0.0) {
      continue;
    }
    const Weighed taken = pixel(std::clamp(index, 0, from_size - 1));
    sum.red += taken.red * weight;
    sum.green += taken.green * weight;
    sum.blue += taken.blue * weight;
    sum.alpha += taken.alpha * weight;
    weights += weight;
  }
  if (weights <= 0.0) {
    return {};
  }
  return {.red = sum.red / weights, .green = sum.green / weights, .blue = sum.blue / weights, .alpha = sum.alpha / weights};
}

/**
 * @brief A channel as a fine one.
 * @param value The channel, `0` to `255`.
 * @return It times `256`, rounded, `0` to `kFineFull`.
 */
std::uint16_t FineOf(double value) {
  return static_cast<std::uint16_t>(std::clamp(std::lround(value * kFineUnit), 0L, static_cast<long>(kFineFull)));
}

/**
 * @brief A weighed pixel as a fine one.
 * @param weighed The pixel.
 * @return It, its color never above its opacity.
 */
FinePixel FinePixelOf(const Weighed &weighed) {
  const std::uint16_t alpha = FineOf(weighed.alpha);
  return {.color = {.red = std::min(alpha, FineOf(weighed.red)),
                    .green = std::min(alpha, FineOf(weighed.green)),
                    .blue = std::min(alpha, FineOf(weighed.blue))},
          .alpha = alpha};
}

/**
 * @brief Whether a picture can be resized.
 * @param picture The picture.
 * @return `true` for sides from `1` up and `width` times `height` pixels.
 */
bool Whole(const ArgbPicture &picture) {
  return picture.width >= 1 && picture.height >= 1 &&
         picture.pixels.size() == static_cast<std::size_t>(picture.width) * static_cast<std::size_t>(picture.height);
}

}  // namespace

bool Enlarge(const ArgbPicture &from, int scale, std::span<FinePixel> to) {
  if (!Whole(from) || scale < 1) {
    return false;
  }
  const auto from_columns = static_cast<std::size_t>(from.width);
  const std::size_t to_columns = from_columns * static_cast<std::size_t>(scale);
  const std::size_t to_rows = static_cast<std::size_t>(from.height) * static_cast<std::size_t>(scale);
  if (to.size() != to_columns * to_rows) {
    return false;
  }
  const auto multiple = static_cast<std::size_t>(scale);
  for (std::size_t row = 0; row < to_rows; ++row) {
    for (std::size_t column = 0; column < to_columns; ++column) {
      const std::uint32_t pixel = prvsly::At(from.pixels, ((row / multiple) * from_columns) + (column / multiple));
      prvsly::At(to, (row * to_columns) + column) = FinePixelOf(Premultiplied(pixel));
    }
  }
  return true;
}

bool Resample(const ArgbPicture &from, std::span<FinePixel> to, int to_width, int to_height) {
  if (!Whole(from) || to_width < 1 || to_height < 1 ||
      to.size() != static_cast<std::size_t>(to_width) * static_cast<std::size_t>(to_height)) {
    return false;
  }
  const auto from_columns = static_cast<std::size_t>(from.width);
  const auto to_columns = static_cast<std::size_t>(to_width);
  prvsly::HeapArray<Weighed> across;
  if (!across.Allocate(to_columns * static_cast<std::size_t>(from.height))) {
    return false;
  }
  const std::span<Weighed> step = across.Span();
  for (int row = 0; row < from.height; ++row) {
    const std::size_t row_start = static_cast<std::size_t>(row) * from_columns;
    for (int column = 0; column < to_width; ++column) {
      prvsly::At(step, (static_cast<std::size_t>(row) * to_columns) + static_cast<std::size_t>(column)) =
          UnderTent(from.width, TentOf({.from_size = from.width, .to_size = to_width}, column), [&from, row_start](int index) {
            return Premultiplied(prvsly::At(from.pixels, row_start + static_cast<std::size_t>(index)));
          });
    }
  }
  for (int row = 0; row < to_height; ++row) {
    const Tent tent = TentOf({.from_size = from.height, .to_size = to_height}, row);
    for (int column = 0; column < to_width; ++column) {
      const auto at = static_cast<std::size_t>(column);
      prvsly::At(to, (static_cast<std::size_t>(row) * to_columns) + at) =
          FinePixelOf(UnderTent(from.height, tent, [step, to_columns, at](int index) {
            return prvsly::At(step, (static_cast<std::size_t>(index) * to_columns) + at);
          }));
    }
  }
  return true;
}

}  // namespace av
