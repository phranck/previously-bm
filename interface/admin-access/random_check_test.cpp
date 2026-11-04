/**
 * @file random_check_test.cpp
 * @brief Tests the check of the source of randomness at start (`random_check.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-access/random_check.hpp"

#include <array>
#include <cstdint>

namespace {

using prvsly::admin::DrawLooksSound;
using prvsly::test::Check;

constexpr const char *kName = "random check";

void TestDraws() {
  std::array<std::uint8_t, 32> first{};
  std::array<std::uint8_t, 32> second{};
  for (std::size_t index = 0; index < first.size(); ++index) {
    first.at(index) = static_cast<std::uint8_t>(index + 1);
    second.at(index) = static_cast<std::uint8_t>(index + 2);
  }
  Check(DrawLooksSound(first, second), kName, "two different blocks of bytes are a working source");
  Check(!DrawLooksSound(first, first), kName, "two equal blocks are not");
  const std::array<std::uint8_t, 32> zeros{};
  Check(!DrawLooksSound(zeros, second) && !DrawLooksSound(first, zeros) && !DrawLooksSound(zeros, zeros), kName, "a block of zeros is not");
  std::array<std::uint8_t, 31> shorter{};
  shorter.fill(7);
  Check(!DrawLooksSound(first, shorter), kName, "two blocks of different sizes are not comparable");
  Check(!DrawLooksSound({}, {}), kName, "no bytes are not a draw");
  std::array<std::uint8_t, 32> last_differs = first;
  last_differs.at(31) = static_cast<std::uint8_t>(last_differs.at(31) + 1);
  Check(DrawLooksSound(first, last_differs), kName, "blocks that differ in the last byte only differ");
}

}  // namespace

int main() {
  TestDraws();
  return prvsly::test::Finish();
}
