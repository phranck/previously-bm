//
// boot_trail_test.cpp
//
// Tests the board's speed streaks (core/boot/boot_trail.hpp): the trail is
// twice the board's width, keeps the board's colors as bands, is strongest
// under the board and fades out towards the left, leaves a clear board
// clear, and refuses a board whose pixels don't fit its size.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/boot/boot_trail.hpp"
#include "core/memory/heap_array.hpp"
#include "core/memory/span_at.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace {

using prvsly::boot::Trail;
using prvsly::test::Check;

/// Where a pixel's opacity starts: bit `24`.
constexpr unsigned kAlphaShift = 24;
/// The color under a pixel's opacity.
constexpr std::uint32_t kColorMask = 0x00FFFFFFU;
/// An opaque red and an opaque blue.
constexpr std::uint32_t kRed = 0xFFFF0000U;
constexpr std::uint32_t kBlue = 0xFF0000FFU;
/// The width of the board whose fading is tested.
constexpr std::size_t kWidth = 8;

/**
 * @brief A pixel's opacity.
 * @param pixel `0xAARRGGBB`.
 * @return `0` to `255`.
 */
unsigned Opacity(std::uint32_t pixel) { return pixel >> kAlphaShift; }

void TestBands() {
  const char *name = "bands";
  // A board one column wide and two rows tall, red over blue.
  const std::array<std::uint32_t, 2> board{kRed, kBlue};
  prvsly::HeapArray<std::uint32_t> made;
  Check(Trail(board, 1, 2, made) && made.Span().size() == 4, name, "the trail is twice the board's width");
  const std::span<std::uint32_t> trail = made.Span();
  Check((prvsly::At(trail, 0) & kColorMask) == (kRed & kColorMask) && (prvsly::At(trail, 2) & kColorMask) == (kBlue & kColorMask),
        name, "each row keeps its color");
  Check(Opacity(prvsly::At(trail, 1)) > Opacity(prvsly::At(trail, 0)) && Opacity(prvsly::At(trail, 0)) > 0, name,
        "strongest under the board, fading out towards the left");
}

void TestFading() {
  const char *name = "fading";
  const std::array<std::uint32_t, kWidth> board{kRed, kRed, kRed, kRed, kRed, kRed, kRed, kRed};
  prvsly::HeapArray<std::uint32_t> made;
  Check(Trail(board, static_cast<int>(kWidth), 1, made), name, "a row of red smears");
  const std::span<std::uint32_t> trail = made.Span();
  // The left half is what shows beside the board.
  bool falling = true;
  for (std::size_t column = 1; column < kWidth; ++column) {
    falling = falling && Opacity(prvsly::At(trail, column - 1)) <= Opacity(prvsly::At(trail, column));
  }
  Check(falling, name, "beside the board its opacity never rises towards the left");
  Check(Opacity(prvsly::At(trail, 0)) * 4 < Opacity(prvsly::At(trail, kWidth - 1)), name, "and has nearly faded out at its end");
}

void TestClearAndRefused() {
  const char *name = "clear";
  const std::array<std::uint32_t, 6> board{};
  prvsly::HeapArray<std::uint32_t> made;
  bool clear = Trail(board, 3, 2, made);
  for (const std::uint32_t pixel : made.Span()) {
    clear = clear && pixel == 0U;
  }
  Check(clear, name, "a clear board leaves a clear trail");
  Check(!Trail(board, 4, 2, made) && made.Empty() && !Trail(board, 0, 6, made) && !Trail({}, 1, 1, made), name,
        "pixels that don't fit the size, or a side below 1, give none");
}

}  // namespace

int main() {
  TestBands();
  TestFading();
  TestClearAndRefused();
  return prvsly::test::Finish();
}
