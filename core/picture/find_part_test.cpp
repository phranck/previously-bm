//
// find_part_test.cpp
//
// Tests the search for a part of a picture (core/picture/find_part.hpp): a
// part found wherever it stands, at the edges as well, a part one pixel off
// found nowhere, a part that would reach past the picture, rows a pitch
// apart wider than the picture, and the empty cases.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/picture/find_part.hpp"

#include "core/testing/check.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace {

using prvsly::ContainsPart;
using prvsly::Rgb565Area;
using prvsly::test::Check;

constexpr const char *kName = "find part";
/// The picture's columns and rows in these tests.
constexpr int kWidth = 40;
constexpr int kHeight = 30;  ///< As `kWidth`.
/// The picture's pixels a row: wider than it, as a frame buffer's pitch is.
constexpr std::size_t kPitch = 48;
/// The picture's ground: `0x8410`, a gray.
constexpr std::uint16_t kGround = 0x8410;
/// The part's columns and rows.
constexpr int kPartWidth = 5;
constexpr int kPartHeight = 4;  ///< As `kPartWidth`.

/** @brief A picture of the ground alone, `kPitch` pixels a row. */
std::vector<std::uint16_t> Ground() { return std::vector<std::uint16_t>(kPitch * kHeight, kGround); }

/** @brief A part of a few colors, none of them the ground's. */
std::vector<std::uint16_t> Part() {
  std::vector<std::uint16_t> part(static_cast<std::size_t>(kPartWidth) * kPartHeight);
  for (std::size_t at = 0; at < part.size(); ++at) {
    part.at(at) = static_cast<std::uint16_t>(at % 3 == 0 ? 0x0000 : 0xFFFF);
  }
  return part;
}

/**
 * @brief Draws the part into the picture.
 * @param picture The picture, `kPitch` pixels a row.
 * @param part The part.
 * @param column Where its left column goes.
 * @param row Where its top row goes.
 */
void Paste(std::vector<std::uint16_t> &picture, const std::vector<std::uint16_t> &part, int column, int row) {
  for (int down = 0; down < kPartHeight; ++down) {
    for (int across = 0; across < kPartWidth; ++across) {
      picture.at((static_cast<std::size_t>(row + down) * kPitch) + static_cast<std::size_t>(column + across)) =
          part.at((static_cast<std::size_t>(down) * kPartWidth) + static_cast<std::size_t>(across));
    }
  }
}

/** @brief The picture as an area of `kWidth` by `kHeight`. */
Rgb565Area AreaOf(const std::vector<std::uint16_t> &picture) {
  return {.pixels = picture, .pitch = kPitch, .width = kWidth, .height = kHeight};
}

/** @brief The part as an area. */
Rgb565Area PartArea(const std::vector<std::uint16_t> &part) {
  return {.pixels = part, .pitch = kPartWidth, .width = kPartWidth, .height = kPartHeight};
}

void TestFound() {
  const std::vector<std::uint16_t> part = Part();
  std::vector<std::uint16_t> picture = Ground();
  Check(!ContainsPart(AreaOf(picture), PartArea(part)), kName, "a picture without the part does not contain it");
  Paste(picture, part, 11, 7);
  Check(ContainsPart(AreaOf(picture), PartArea(part)), kName, "the part is found where it stands");
  std::vector<std::uint16_t> corner = Ground();
  Paste(corner, part, kWidth - kPartWidth, kHeight - kPartHeight);
  Check(ContainsPart(AreaOf(corner), PartArea(part)), kName, "and in the bottom right corner");
  std::vector<std::uint16_t> origin = Ground();
  Paste(origin, part, 0, 0);
  Check(ContainsPart(AreaOf(origin), PartArea(part)), kName, "and in the top left one");
}

void TestNotFound() {
  const std::vector<std::uint16_t> part = Part();
  std::vector<std::uint16_t> picture = Ground();
  Paste(picture, part, 11, 7);
  picture.at((static_cast<std::size_t>(7 + kPartHeight - 1) * kPitch) + 11 + kPartWidth - 1) ^= 0x0001U;
  Check(!ContainsPart(AreaOf(picture), PartArea(part)), kName, "a part one pixel off is found nowhere");
  // Beyond the picture's width, in the pitch's spare pixels: no part of it.
  std::vector<std::uint16_t> beyond = Ground();
  Paste(beyond, part, kWidth - 2, 3);
  Check(!ContainsPart(AreaOf(beyond), PartArea(part)), kName, "a part that reaches past the picture's width is not in it");
}

void TestEmpty() {
  const std::vector<std::uint16_t> part = Part();
  const std::vector<std::uint16_t> picture = Ground();
  Check(!ContainsPart({}, PartArea(part)) && !ContainsPart(AreaOf(picture), {}), kName,
        "an empty picture contains nothing, and an empty part is not looked for");
  const std::vector<std::uint16_t> short_rows(kPitch * (kHeight - 1), kGround);
  Check(!ContainsPart(AreaOf(short_rows), PartArea(part)), kName, "a picture whose pixels are fewer than its rows need is not read");
  const std::vector<std::uint16_t> pixel{1};
  const Rgb565Area overflowing{.pixels = pixel,
                               .pitch = (std::numeric_limits<std::size_t>::max() / 2) + 1,
                               .width = 1, .height = 3};
  Check(!ContainsPart(overflowing, {.pixels = pixel, .pitch = 1, .width = 1, .height = 1}), kName,
        "a row size that would overflow is refused before matching the first row");
}

}  // namespace

int main() {
  TestFound();
  TestNotFound();
  TestEmpty();
  return prvsly::test::Finish();
}
