//
// boot_fade_test.cpp
//
// Tests how much of the boot screen's device and wordmark shows at a time
// (core/boot/boot_fade.hpp): nothing before and during the delay, an eased
// rise during the fade in, whole while they stand, an eased fall during the
// fade out, and none once the boot screen's time is up or for times that
// can't be shown; and CSS's ease-in-out along the way.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/boot/boot_fade.hpp"
#include "core/testing/check.hpp"

#include <cmath>
#include <optional>

namespace {

using prvsly::boot::Duration;
using prvsly::boot::Eased;
using prvsly::boot::Fade;
using prvsly::boot::kEaseInOut;
using prvsly::boot::ShownAt;
using prvsly::test::Check;

/// How near two progresses count as the same: `1e-6`.
constexpr double kNear = 1e-6;

/**
 * @brief Whether a shown share is a value.
 * @param shown The share, or none.
 * @param value The value.
 * @return `true` where there is a share within `kNear` of it.
 */
bool Is(std::optional<double> shown, double value) { return shown && std::fabs(*shown - value) < kNear; }

void TestEasing() {
  const char *name = "ease-in-out";
  Check(std::fabs(Eased(kEaseInOut, 0.0)) < kNear && std::fabs(Eased(kEaseInOut, 1.0) - 1.0) < kNear, name, "runs from 0 to 1");
  Check(std::fabs(Eased(kEaseInOut, 0.5) - 0.5) < kNear, name, "is halfway at half the time, as it is symmetric");
  Check(Eased(kEaseInOut, 0.1) < 0.1 && Eased(kEaseInOut, 0.9) > 0.9, name, "starts and ends slower than a straight line");
  Check(std::fabs(Eased(kEaseInOut, -1.0)) < kNear && std::fabs(Eased(kEaseInOut, 2.0) - 1.0) < kNear, name,
        "takes a share outside to the nearer end");
}

/// The times `TestFade()` runs with, fixed here so its checks hold whatever
/// times the boot screen runs with: `0.5` seconds alone, `0.5` fading in,
/// `2.0` standing and `0.5` fading out, `3.5` seconds in all.
constexpr Fade kTimes{.delay = 0.5, .fade_in = 0.5, .stand = 2.0, .fade_out = 0.5};

void TestFade() {
  const char *name = "fade";
  Check(std::fabs(Duration(kTimes) - 3.5) < kNear, name, "the four times make the duration");
  Check(Is(ShownAt(-1.0, kTimes), 0.0) && Is(ShownAt(0.0, kTimes), 0.0) && Is(ShownAt(0.49, kTimes), 0.0), name,
        "nothing of the device before and during the delay, the gradient alone");
  Check(Is(ShownAt(0.75, kTimes), 0.5) && *ShownAt(0.55, kTimes) > 0.0 && *ShownAt(0.55, kTimes) < 0.1, name,
        "the fade in rises along ease-in-out, halfway at its middle");
  Check(Is(ShownAt(1.0, kTimes), 1.0) && Is(ShownAt(2.99, kTimes), 1.0), name, "whole while it stands");
  Check(Is(ShownAt(3.25, kTimes), 0.5) && *ShownAt(3.45, kTimes) < 0.1, name, "the fade out falls along it");
  Check(!ShownAt(3.5, kTimes) && !ShownAt(10.0, kTimes), name, "none once the time is up, and the boot screen ends");
  Check(!ShownAt(1.0, {.fade_in = 0.0}) && !ShownAt(1.0, {.delay = -1.0}) && !ShownAt(1.0, {.fade_out = 0.0}), name,
        "none for times that can't be shown");
}

}  // namespace

int main() {
  TestEasing();
  TestFade();
  return prvsly::test::Finish();
}
