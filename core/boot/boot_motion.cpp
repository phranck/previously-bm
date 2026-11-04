/**
 * @file boot_motion.cpp
 * @brief The boot screen's motion: see `boot_motion.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/boot/boot_motion.hpp"

#include <algorithm>
#include <cmath>

namespace prvsly::boot {

namespace {

/// How often the share of the time is halved to find it on the curve:
/// `40`, which leaves an error of a 2 to the 40th, far below a pixel.
constexpr int kEasingSteps = 40;
/// The weight of a cubic Bézier's inner controls: `3`.
constexpr double kBezierWeight = 3.0;
/// The sides of the middle the board glides across: `2`, before and after.
constexpr double kSides = 2.0;
/// The time either side of a moment over which the board's speed is read
/// off its way: `0.001` seconds, far shorter than a frame.
constexpr double kSpeedSpan = 0.001;

/**
 * @brief A cubic Bézier from `0` to `1` along one axis.
 * @param first The first control point on that axis.
 * @param second The second.
 * @param at Where along the curve, `0` to `1`.
 * @return The position on that axis.
 */
double Along(double first, double second, double at) {
  const double rest = 1.0 - at;
  return (kBezierWeight * rest * rest * at * first) + (kBezierWeight * rest * at * at * second) + (at * at * at);
}

/**
 * @brief Where the board's left edge stands in the middle of the screen.
 * @param stage The screen and the board.
 * @return The column, a whole number, half a column rounding away from
 *         `0`.
 */
double Middle(const Stage &stage) {
  return std::round((static_cast<double>(stage.screen_width) - static_cast<double>(stage.board_width)) / kSides);
}

/**
 * @brief Where the board's left edge stands at a time, animated.
 * @param seconds The time since the first frame, from `0` up.
 * @param motion How it moves, its times above `0`.
 * @param stage The screen and the board, their widths from `1` up.
 * @return The column, as a real number, or none once it has flown out.
 */
std::optional<double> PlaceAt(double seconds, const Motion &motion, const Stage &stage) {
  const double middle = Middle(stage);
  const double from = -static_cast<double>(stage.board_width);
  const double glide_from = middle - motion.glide;
  const double glide_to = middle + motion.glide;
  const double to = static_cast<double>(stage.screen_width) + static_cast<double>(stage.reach);
  const double glide_speed = (glide_to - glide_from) / motion.time;
  if (seconds < motion.fly_in) {
    return from + (glide_speed * seconds) +
           ((glide_from - from - (glide_speed * motion.fly_in)) * Eased(kEaseOut, seconds / motion.fly_in));
  }
  if (seconds < motion.fly_in + motion.time) {
    return glide_from + (glide_speed * (seconds - motion.fly_in));
  }
  const double out = seconds - motion.fly_in - motion.time;
  if (out >= motion.fly_out) {
    return std::nullopt;
  }
  return glide_to + (glide_speed * out) + ((to - glide_to - (glide_speed * motion.fly_out)) * Eased(kEaseIn, out / motion.fly_out));
}

/**
 * @brief How much of what comes and goes with the flights shows at a time:
 *        it comes in along the flight in's curve, stands whole between, and
 *        goes along the flight out's.
 * @param seconds The time since the first frame, from `0` up.
 * @param motion How it moves, its times above `0`.
 * @return `0` to `1`.
 */
double ShownAt(double seconds, const Motion &motion) {
  if (seconds < motion.fly_in) {
    return Eased(kEaseOut, seconds / motion.fly_in);
  }
  if (seconds < motion.fly_in + motion.time) {
    return 1.0;
  }
  return 1.0 - Eased(kEaseIn, (seconds - motion.fly_in - motion.time) / motion.fly_out);
}

/**
 * @brief Whether a motion and a stage can be shown.
 * @param motion How it moves.
 * @param stage The screen and the board.
 * @return `true` for times above `0`, a glide and a streak time from `0`
 *         up, widths from `1` up and a reach from `0` up.
 */
bool Showable(const Motion &motion, const Stage &stage) {
  return motion.time > 0.0 && motion.fly_in > 0.0 && motion.fly_out > 0.0 && motion.glide >= 0.0 && motion.streak >= 0.0 &&
         stage.screen_width >= 1 && stage.board_width >= 1 && stage.reach >= 0;
}

}  // namespace

double Eased(const Easing &easing, double share) {
  const double time = std::clamp(share, 0.0, 1.0);
  const double first = std::clamp(easing.x1, 0.0, 1.0);
  const double second = std::clamp(easing.x2, 0.0, 1.0);
  // The curve's time only rises from 0 to 1 while both controls' times lie
  // between, so halving finds the one place that has the share.
  double low = 0.0;
  double high = 1.0;
  for (int step = 0; step < kEasingSteps; ++step) {
    const double at = (low + high) / kSides;
    if (Along(first, second, at) < time) {
      low = at;
    } else {
      high = at;
    }
  }
  return Along(easing.y1, easing.y2, (low + high) / kSides);
}

double Duration(const Motion &motion) { return motion.fly_in + motion.time + motion.fly_out; }

std::optional<Frame> FrameAt(enum prvsly_boot_screen kind, double seconds, const Motion &motion, const Stage &stage) {
  if (kind == PRVSLY_BOOT_NONE || seconds < 0.0 || seconds >= Duration(motion) || !Showable(motion, stage)) {
    return std::nullopt;
  }
  const double shown = ShownAt(seconds, motion);
  if (kind == PRVSLY_BOOT_STILL) {
    return Frame{.board_left = static_cast<int>(Middle(stage)),
                 .streak = 0,
                 .board_shown = shown,
                 .wordmark_shown = shown};
  }
  const std::optional<double> place = PlaceAt(seconds, motion, stage);
  if (!place) {
    return std::nullopt;
  }
  // The speed is read off the way either side of the moment, inside the
  // boot screen's time, so it is the flight's at either end.
  const double before = std::max(0.0, seconds - kSpeedSpan);
  const double after = std::min(Duration(motion) - kSpeedSpan, seconds + kSpeedSpan);
  const std::optional<double> from = PlaceAt(before, motion, stage);
  const std::optional<double> to = PlaceAt(after, motion, stage);
  const double speed = (after > before && from && to) ? (*to - *from) / (after - before) : 0.0;
  const double glide_speed = kSides * motion.glide / motion.time;
  const auto reach = static_cast<double>(stage.reach);
  const double share = stage.reach > 0 ? std::clamp((speed - glide_speed) * motion.streak / reach, 0.0, 1.0) : 0.0;
  return Frame{.board_left = static_cast<int>(std::lround(*place)),
               .streak = static_cast<int>(std::lround(share * reach)),
               .board_shown = 1.0,
               .wordmark_shown = shown};
}

}  // namespace prvsly::boot
