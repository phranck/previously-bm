/**
 * @file dither.cpp
 * @brief Ordered dithering into RGB565: see `dither.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/picture/dither.hpp"

#include "core/memory/span_at.hpp"
#include "core/picture/rgb565.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace av {

namespace {

/// The side of the Bayer matrix: `8` places across and down.
constexpr std::size_t kMatrixSide = 8;
/// The lowest bits of a column or a row that pick its place: `7`.
constexpr unsigned kMatrixMask = kMatrixSide - 1;
/// A byte's largest value, `255`, which a level's share is counted against.
constexpr std::uint32_t kByteMax = 0xFFU;
/// The places of the matrix: `64`.
constexpr std::uint32_t kPlaces = kMatrixSide * kMatrixSide;
/// A whole level in the fine units a level is counted in: `256`.
constexpr std::uint32_t kWholeLevel = std::uint32_t{1} << kFineBits;

/// The 8 by 8 Bayer matrix: each place's rank, `0` to `63`, so that the
/// places up to any rank spread evenly over the matrix.
constexpr std::array<std::array<std::uint8_t, kMatrixSide>, kMatrixSide> kBayer{{
    {0, 32, 8, 40, 2, 34, 10, 42},
    {48, 16, 56, 24, 50, 18, 58, 26},
    {12, 44, 4, 36, 14, 46, 6, 38},
    {60, 28, 52, 20, 62, 30, 54, 22},
    {3, 35, 11, 43, 1, 33, 9, 41},
    {51, 19, 59, 27, 49, 17, 57, 25},
    {15, 47, 7, 39, 13, 45, 5, 37},
    {63, 31, 55, 23, 61, 29, 53, 21},
}};

/**
 * @brief The share of a level a place adds before its channel is cut to a
 *        whole level.
 * @param column The pixel's column, any.
 * @param row Its row, any.
 * @return In 256ths of a level, `2` to `254`: the middle of the place's
 *         rank among the matrix's `64`, so a channel `n` 256ths past a level
 *         takes the level above at about `n` of every `256` places.
 */
std::uint32_t ThresholdAt(int column, int row) {
  const std::size_t across = static_cast<unsigned>(column) & kMatrixMask;
  const std::size_t down = static_cast<unsigned>(row) & kMatrixMask;
  const std::uint32_t rank = prvsly::At(std::span{prvsly::At(std::span{kBayer}, down)}, across);
  return ((rank * kWholeLevel) + (kWholeLevel / 2)) / kPlaces;
}

/**
 * @brief One channel's level.
 * @param fine The channel, `0` to `0xFFFF`.
 * @param largest Its largest level: `31` for red and blue, `63` for green.
 * @param threshold The place's share (`ThresholdAt()`).
 * @return The level, `0` to @p largest.
 */
std::uint32_t LevelOf(std::uint16_t fine, std::uint32_t largest, std::uint32_t threshold) {
  const std::uint32_t scaled = (std::uint32_t{fine} * largest) / kByteMax;
  return std::min(largest, (scaled + threshold) >> kFineBits);
}

}  // namespace

std::uint16_t Dithered565(FineColor color, int column, int row) {
  using namespace rgb565;
  const std::uint32_t threshold = ThresholdAt(column, row);
  return static_cast<std::uint16_t>((LevelOf(color.red, kRedMax, threshold) << kRedShift) |
                                    (LevelOf(color.green, kGreenMax, threshold) << kGreenShift) |
                                    LevelOf(color.blue, kBlueMax, threshold));
}

}  // namespace av
