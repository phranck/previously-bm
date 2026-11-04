/**
 * @file test_card.cpp
 * @brief The test card: see `test_card.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/test-api/test_card.hpp"

#include "core/memory/span_at.hpp"
#include "core/picture/rgb565.hpp"

#include <algorithm>
#include <cstddef>

namespace prvsly {

namespace {

/// NeXTSTEP's light gray, each channel `0xAA`: the checker's even pixels.
constexpr std::uint16_t kLightGray = av::Rgb565FromRgb(0xAA, 0xAA, 0xAA);
/// NeXTSTEP's dark gray, each channel `0x55`: the checker's odd pixels.
constexpr std::uint16_t kDarkGray = av::Rgb565FromRgb(0x55, 0x55, 0x55);
/// White: the outer ring.
constexpr std::uint16_t kWhite = av::Rgb565FromRgb(0xFF, 0xFF, 0xFF);
/// Black: the inner ring and the cross.
constexpr std::uint16_t kBlack = av::Rgb565FromRgb(0x00, 0x00, 0x00);
/// The white ring: the card's outermost pixels, `0` from its edge.
constexpr int kWhiteRing = 0;
/// The black ring: the pixels `1` in from its edge.
constexpr int kBlackRing = 1;
/// The checker's period: `2` pixels, one of each gray, either way.
constexpr int kCheckerPeriod = 2;
/// The cross's column: the card's middle, `400`.
constexpr int kMiddleColumn = kTestCardWidth / 2;
/// The cross's row: the card's middle, `300`.
constexpr int kMiddleRow = kTestCardHeight / 2;

/**
 * @brief One pixel of the test card.
 * @param column Its column, from `0` to below `kTestCardWidth`.
 * @param row Its row, from `0` to below `kTestCardHeight`.
 * @return White in the outer ring, black in the inner ring and on the
 *         cross, and else light gray where the column and row add up even and
 *         dark gray where odd.
 */
std::uint16_t CardPixel(int column, int row) {
  const int ring = std::min({column, row, kTestCardWidth - 1 - column, kTestCardHeight - 1 - row});
  if (ring == kWhiteRing) {
    return kWhite;
  }
  if (ring == kBlackRing || column == kMiddleColumn || row == kMiddleRow) {
    return kBlack;
  }
  return (column + row) % kCheckerPeriod == 0 ? kLightGray : kDarkGray;
}

}  // namespace

void DrawTestCard(std::span<std::uint16_t> pixels) {
  if (pixels.size() < static_cast<std::size_t>(kTestCardWidth) * kTestCardHeight) {
    return;
  }
  std::size_t index = 0;
  for (int row = 0; row < kTestCardHeight; row++) {
    for (int column = 0; column < kTestCardWidth; column++) {
      At(pixels, index++) = CardPixel(column, row);
    }
  }
}

}  // namespace prvsly
