/**
 * @file boot_trail.cpp
 * @brief The board's speed streaks: see `boot_trail.hpp`.
 *
 * Each row of the trail comes from the same row of the board alone, so the
 * trail is laid down a row at a time, in two buffers a row long.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/boot/boot_trail.hpp"

#include "core/memory/span_at.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace prvsly::boot {

namespace {

/// The channels of a pixel: red, green, blue and opacity.
constexpr std::size_t kChannels = 4;
/// Where opacity stands among them.
constexpr std::size_t kOpacity = 3;
/// The bits of a channel in a pixel: `8`.
constexpr unsigned kChannelBits = 8;
/// One channel's largest value: `255`.
constexpr double kChannelMax = 255.0;
/// One channel, in a pixel's low bits.
constexpr std::uint32_t kChannelMask = 0xFFU;
/// Where each channel starts in `0xAARRGGBB`, in the order of `kChannels`.
constexpr std::array<unsigned, kChannels> kShifts = {2 * kChannelBits, kChannelBits, 0, 3 * kChannelBits};
/// The opacity below which a pixel of the trail counts as clear, as
/// `site/hero.py` divides its colors only above it: `0.002`.
constexpr double kClearBelow = 0.002;
/// Half a step, which rounds a share to the nearest byte.
constexpr double kHalf = 0.5;

/// A pixel as shares of its channels, `0` to `1`, its color premultiplied
/// by its opacity.
using Shares = std::array<double, kChannels>;

/**
 * @brief One channel of a pixel as a share.
 * @param pixel The pixel, `0xAARRGGBB`.
 * @param channel Which, an index into `kShifts`.
 * @return `0` to `1`.
 */
double ShareOf(std::uint32_t pixel, std::size_t channel) {
  return static_cast<double>((pixel >> kShifts.at(channel)) & kChannelMask) / kChannelMax;
}

/**
 * @brief A share as a channel's byte.
 * @param share Any; outside `0` to `1` it is taken to the nearer end.
 * @return The byte, `0` to `255`, half rounding up, in a pixel's low bits.
 */
std::uint32_t ByteOf(double share) {
  return static_cast<std::uint32_t>((std::clamp(share, 0.0, 1.0) * kChannelMax) + kHalf);
}

/**
 * @brief Where each copy lies and what it weighs.
 * @param reach How far the trail reaches, in columns.
 * @param at Each copy's first column, filled in.
 * @param weights Each copy's weight, filled in.
 * @return All the weights together, which every pixel is divided by.
 */
double Copies(std::size_t reach, std::array<std::size_t, kStreakCopies> &at, std::array<double, kStreakCopies> &weights) {
  double total = 0.0;
  for (std::size_t copy = 0; copy < at.size(); ++copy) {
    const double share = static_cast<double>(copy) / static_cast<double>(kStreakCopies - 1);
    weights.at(copy) = std::pow(1.0 - share, kStreakFalloff);
    total += weights.at(copy);
    at.at(copy) = reach - static_cast<std::size_t>(std::lround(share * static_cast<double>(reach)));
  }
  return total;
}

}  // namespace

bool Trail(std::span<const std::uint32_t> board, int width, int height, HeapArray<std::uint32_t> &trail) {
  trail.Reset();
  if (width < 1 || height < 1 || board.size() != static_cast<std::size_t>(width) * static_cast<std::size_t>(height)) {
    return false;
  }
  const auto columns = static_cast<std::size_t>(width);
  const auto rows = static_cast<std::size_t>(height);
  const std::size_t trail_columns = static_cast<std::size_t>(kTrailWidths) * columns;
  HeapArray<Shares> source;
  HeapArray<Shares> laid;
  if (!source.Allocate(columns) || !laid.Allocate(trail_columns) || !trail.Allocate(trail_columns * rows)) {
    trail.Reset();
    return false;
  }
  std::array<std::size_t, kStreakCopies> at{};
  std::array<double, kStreakCopies> weights{};
  const double total = Copies(columns, at, weights);
  for (std::size_t row = 0; row < rows; ++row) {
    for (std::size_t column = 0; column < columns; ++column) {
      const std::uint32_t pixel = At(board, (row * columns) + column);
      const double opacity = ShareOf(pixel, kOpacity);
      Shares &shares = At(source.Span(), column);
      for (std::size_t channel = 0; channel < kOpacity; ++channel) {
        shares.at(channel) = ShareOf(pixel, channel) * opacity;
      }
      shares.at(kOpacity) = opacity;
    }
    laid.Fill(Shares{});
    for (std::size_t copy = 0; copy < at.size(); ++copy) {
      for (std::size_t column = 0; column < columns; ++column) {
        const Shares &from = At(source.Span(), column);
        Shares &into = At(laid.Span(), at.at(copy) + column);
        for (std::size_t channel = 0; channel < kChannels; ++channel) {
          into.at(channel) += from.at(channel) * weights.at(copy);
        }
      }
    }
    // Divided by all that was laid down rather than by the peak, so the
    // trail keeps the board's own strength where the copies pile up and
    // fades from there, as site/hero.py divides it.
    for (std::size_t column = 0; column < trail_columns; ++column) {
      const Shares &sum = At(laid.Span(), column);
      const double opacity = std::min(1.0, sum.at(kOpacity) / total);
      const double divisor = opacity > kClearBelow ? opacity * total : total;
      std::uint32_t pixel = ByteOf(opacity) << kShifts.at(kOpacity);
      for (std::size_t channel = 0; channel < kOpacity; ++channel) {
        pixel |= ByteOf(sum.at(channel) / divisor) << kShifts.at(channel);
      }
      At(trail.Span(), (row * trail_columns) + column) = pixel;
    }
  }
  return true;
}

}  // namespace prvsly::boot
