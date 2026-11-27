/**
 * @file refresh_wait_test.cpp
 * @brief Tests when a frame handed to an HVS has had its refresh
 *        (`refresh_wait.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/picture/refresh_wait.hpp"

#include "core/testing/check.hpp"

namespace {

using prvsly::RefreshShown;
using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "refresh wait";
/// The HVS's frame count as the frame was handed over in the tests: `17`.
constexpr unsigned kFrom = 17;
/// The count one refresh later: `18`.
constexpr unsigned kNext = kFrom + 1;
/// The largest count, after which it starts at `0` again: `63`,
/// `hvs::FrameCountMask`.
constexpr unsigned kLastCount = 63;

/** @brief A frame waits for the refresh after it was handed over. */
void TestWaitsForTheNextRefresh() {
  Check(!RefreshShown(kFrom, true, kFrom), kName, "a frame handed over in this refresh still waits");
  Check(RefreshShown(kFrom, true, kNext), kName, "the wait ends once the HVS starts the next frame");
}

/** @brief A flip holds the wait until its buffer is on the screen. */
void TestWaitsForTheFlip() {
  Check(!RefreshShown(kFrom, false, kNext), kName,
        "a flip made after the count moved on waits until the buffer drawn next is off the screen");
}

/** @brief The count's turn from its largest value to `0` is a refresh. */
void TestCountTurnsOver() {
  Check(RefreshShown(kLastCount, true, 0), kName, "the count starting at 0 again ends the wait");
}

}  // namespace

int main() {
  TestWaitsForTheNextRefresh();
  TestWaitsForTheFlip();
  TestCountTurnsOver();
  return prvsly::test::Finish();
}
