//
// test_card_test.cpp
//
// Tests the test card (interface/test-api/test_card.hpp): a white ring at its
// edge, a black one inside it, a black cross through its middle, a checker of
// single pixels in the two grays everywhere else, and nothing drawn into too
// few pixels.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/test-api/test_card.hpp"

#include "core/picture/rgb565.hpp"
#include "core/testing/check.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

using prvsly::kTestCardHeight;
using prvsly::kTestCardWidth;
using prvsly::test::Check;

constexpr const char *kName = "test card";
constexpr std::uint16_t kWhite = 0xFFFF;
constexpr std::uint16_t kBlack = 0x0000;
constexpr std::uint16_t kLightGray = av::Rgb565FromRgb(0xAA, 0xAA, 0xAA);
constexpr std::uint16_t kDarkGray = av::Rgb565FromRgb(0x55, 0x55, 0x55);

/**
 * @brief One pixel of a drawn card.
 * @param card The card's pixels.
 * @param column Its column.
 * @param row Its row.
 * @return The pixel.
 */
std::uint16_t At(const std::vector<std::uint16_t> &card, int column, int row) {
  return card.at((static_cast<std::size_t>(row) * kTestCardWidth) + static_cast<std::size_t>(column));
}

void TestCard() {
  std::vector<std::uint16_t> card(static_cast<std::size_t>(kTestCardWidth) * kTestCardHeight, 1);
  prvsly::DrawTestCard(card);
  Check(At(card, 0, 0) == kWhite && At(card, kTestCardWidth - 1, kTestCardHeight - 1) == kWhite &&
            At(card, 0, kTestCardHeight / 3) == kWhite,
        kName, "the outermost pixels are white");
  Check(At(card, 1, 1) == kBlack && At(card, kTestCardWidth - 2, kTestCardHeight / 3) == kBlack, kName,
        "the ring inside them black");
  Check(At(card, kTestCardWidth / 2, 7) == kBlack && At(card, 7, kTestCardHeight / 2) == kBlack, kName,
        "a black cross through the middle");
  Check(At(card, 2, 2) == kLightGray && At(card, 3, 2) == kDarkGray && At(card, 2, 3) == kDarkGray &&
            At(card, 3, 3) == kLightGray,
        kName, "a checker of single pixels in the two grays elsewhere");

  std::vector<std::uint16_t> short_of_it(card.size() - 1, 1);
  prvsly::DrawTestCard(short_of_it);
  Check(short_of_it.front() == 1 && short_of_it.back() == 1, kName, "nothing drawn into too few pixels");
}

}  // namespace

int main() {
  TestCard();
  return prvsly::test::Finish();
}
