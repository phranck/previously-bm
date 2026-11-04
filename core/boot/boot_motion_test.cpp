//
// boot_motion_test.cpp
//
// Tests the boot screen's motion (core/boot/boot_motion.hpp): CSS's easing
// curves at their ends and against a straight line, the board's way from off
// the left edge through the glide to off the right edge, its speed meeting
// the glide's at both ends of the glide, its streaks whole while it flies and
// gone while it glides, the wordmark and the still board coming and going,
// and what shows nothing.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/boot/boot_motion.hpp"
#include "core/testing/check.hpp"

#include <cmath>
#include <optional>

namespace {

using prvsly::boot::Duration;
using prvsly::boot::Eased;
using prvsly::boot::FrameAt;
using prvsly::boot::kEaseIn;
using prvsly::boot::kEaseOut;
using prvsly::boot::Motion;
using prvsly::boot::Stage;
using prvsly::test::Check;

/// The screen next4 shows it on, and the board at twice its drawing's size.
constexpr Stage kStage{.screen_width = 1024, .board_width = 144, .reach = 144};
/// Where the board stands in the middle of that screen: `(1024 - 144) / 2`.
constexpr int kMiddle = 440;
/// How near two reals have to come to count as the same.
constexpr double kNear = 1e-9;
/// A frame at 60 Hz, in seconds.
constexpr double kFrame = 1.0 / 60.0;
/// The most a whole pixel's rounding moves a column.
constexpr int kRounding = 1;

/**
 * @brief The animated frame at a time, on `kStage` with the defaults.
 * @param seconds The time.
 * @return The frame, or none.
 */
std::optional<prvsly::boot::Frame> Animated(double seconds) {
  return FrameAt(PRVSLY_BOOT_ANIMATED, seconds, Motion{}, kStage);
}

void TestEasing() {
  const char *name = "easing";
  Check(std::fabs(Eased(kEaseOut, 0.0)) < kNear && std::fabs(Eased(kEaseOut, 1.0) - 1.0) < kNear &&
            std::fabs(Eased(kEaseIn, 1.0) - 1.0) < kNear && std::fabs(Eased(kEaseIn, 0.0)) < kNear,
        name, "both start at 0 and end at 1");
  Check(Eased(kEaseOut, 0.5) > 0.5 && Eased(kEaseIn, 0.5) < 0.5, name,
        "ease-out is ahead of a straight line, ease-in behind it");
  Check(Eased(kEaseOut, 0.25) < Eased(kEaseOut, 0.5) && Eased(kEaseOut, 0.5) < Eased(kEaseOut, 0.75), name,
        "it only rises");
  Check(std::fabs(Eased({}, 0.3) - 0.3) < kNear, name, "the default curve is a straight line");
  Check(std::fabs(Eased(kEaseOut, -1.0)) < kNear && std::fabs(Eased(kEaseOut, 2.0) - 1.0) < kNear, name,
        "a share outside is taken to the nearer end");
}

void TestWay() {
  const char *name = "way";
  const Motion motion;
  Check(Animated(0.0) && Animated(0.0)->board_left == -kStage.board_width, name, "it starts just off the left edge");
  const auto glide_from = Animated(motion.fly_in);
  const auto glide_to = Animated(motion.fly_in + motion.time - kNear);
  Check(glide_from && glide_from->board_left == kMiddle - static_cast<int>(motion.glide), name,
        "the glide begins its way before the middle");
  Check(glide_to && std::abs(glide_to->board_left - (kMiddle + static_cast<int>(motion.glide))) <= kRounding, name,
        "and ends its way past the middle");
  Check(!Animated(Duration(motion)) && Animated(Duration(motion) - kFrame), name, "it has flown out once its time is up");
  int previous = Animated(0.0)->board_left;
  bool rising = true;
  for (double seconds = kFrame; seconds < Duration(motion); seconds += kFrame) {
    const auto frame = Animated(seconds);
    rising = rising && frame && frame->board_left >= previous;
    previous = frame ? frame->board_left : previous;
  }
  Check(rising, name, "it never goes back");
  Check(previous > kStage.screen_width - kStage.reach, name, "its last frame stands at the right edge, streaks and all");
}

/**
 * @brief How far the board moves over one frame from a time.
 * @param seconds The time.
 * @return The columns, or `0` where either frame is missing.
 */
int StepAt(double seconds) {
  const auto from = Animated(seconds);
  const auto to = Animated(seconds + kFrame);
  return (from && to) ? to->board_left - from->board_left : 0;
}

void TestSpeed() {
  const char *name = "speed";
  const Motion motion;
  // Each flight's frame next to the glide moves less than a quarter of its
  // frame furthest from it, which a flight at one speed never does.
  Check(StepAt(motion.fly_in - kFrame) * 4 < StepAt(0.0), name, "the flight in slows down into the glide");
  const double out = motion.fly_in + motion.time;
  Check(StepAt(out) * 4 < StepAt(out + motion.fly_out - (2.0 * kFrame)), name, "the flight out speeds up from the glide");
  Check(StepAt(motion.fly_in + 1.0) <= kRounding, name, "the glide moves less than a pixel a frame");
}

void TestStreaks() {
  const char *name = "streaks";
  const Motion motion;
  Check(Animated(0.0)->streak == kStage.reach && Animated(motion.fly_in / 2.0)->streak == kStage.reach, name,
        "whole while it flies in fast");
  Check(Animated(motion.fly_in + kFrame)->streak == 0 && Animated(motion.fly_in + (motion.time / 2.0))->streak == 0, name,
        "gone while it glides");
  Check(Animated(Duration(motion) - kFrame)->streak == kStage.reach, name, "whole again as it flies out");
  Check(FrameAt(PRVSLY_BOOT_ANIMATED, 0.0, motion, {.screen_width = 1024, .board_width = 144, .reach = 0})->streak == 0, name,
        "none where there is no trail");
}

void TestShown() {
  const char *name = "shown";
  const Motion motion;
  Check(Animated(0.0)->wordmark_shown < kNear && Animated(motion.fly_in)->wordmark_shown == 1.0 &&
            Animated(Duration(motion) - kNear)->wordmark_shown < 0.01,
        name, "the wordmark comes in with the flight in and goes with the flight out");
  Check(Animated(0.0)->board_shown == 1.0, name, "the board flying is always whole");
  const auto still_start = FrameAt(PRVSLY_BOOT_STILL, 0.0, motion, kStage);
  const auto still_middle = FrameAt(PRVSLY_BOOT_STILL, motion.fly_in + 1.0, motion, kStage);
  Check(still_start && still_start->board_shown < kNear && still_start->board_left == kMiddle && still_start->streak == 0, name,
        "still, the board stands in the middle without streaks and comes in from nothing");
  Check(still_middle && still_middle->board_shown == 1.0 && still_middle->wordmark_shown == 1.0, name,
        "and stands whole between, the wordmark with it");
  Check(!FrameAt(PRVSLY_BOOT_STILL, Duration(motion), motion, kStage), name, "and has gone once its time is up");
}

void TestNothing() {
  const char *name = "nothing";
  const Motion motion;
  Check(!FrameAt(PRVSLY_BOOT_NONE, 1.0, motion, kStage), name, "off shows nothing");
  Check(!FrameAt(PRVSLY_BOOT_ANIMATED, -0.1, motion, kStage), name, "nor does a time before the first frame");
  Check(!FrameAt(PRVSLY_BOOT_ANIMATED, 0.0, Motion{.time = 0.0}, kStage) &&
            !FrameAt(PRVSLY_BOOT_ANIMATED, 0.0, motion, {.screen_width = 0, .board_width = 144, .reach = 144}),
        name, "nor a motion or a stage that can't be shown");
}

}  // namespace

int main() {
  TestEasing();
  TestWay();
  TestSpeed();
  TestStreaks();
  TestShown();
  TestNothing();
  return prvsly::test::Finish();
}
