/**
 * @file boot_fade.cpp
 * @brief How much of the boot screen's device and wordmark shows: see
 *        `boot_fade.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/boot/boot_fade.hpp"

#include <algorithm>

namespace prvsly::boot {

namespace {

/// How often the share of the time is halved to find it on the curve:
/// `40`, which leaves an error of a 2 to the 40th, far below a frame.
constexpr int kEasingSteps = 40;
/// The weight of a cubic Bézier's inner controls: `3`.
constexpr double kBezierWeight = 3.0;
/// The halves an interval is split into to find a share on the curve: `2`.
constexpr double kHalves = 2.0;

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
 * @brief Whether a fade's times can be shown.
 * @param fade The times.
 * @return `true` for fades above `0` and a delay and a stand from `0` up.
 */
bool Showable(const Fade &fade) { return fade.delay >= 0.0 && fade.fade_in > 0.0 && fade.stand >= 0.0 && fade.fade_out > 0.0; }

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
    const double at = (low + high) / kHalves;
    if (Along(first, second, at) < time) {
      low = at;
    } else {
      high = at;
    }
  }
  return Along(easing.y1, easing.y2, (low + high) / kHalves);
}

double Duration(const Fade &fade) { return fade.delay + fade.fade_in + fade.stand + fade.fade_out; }

std::optional<double> ShownAt(double seconds, const Fade &fade) {
  if (!Showable(fade) || seconds >= Duration(fade)) {
    return std::nullopt;
  }
  const double in_from = fade.delay;
  const double stand_from = in_from + fade.fade_in;
  const double out_from = stand_from + fade.stand;
  if (seconds < in_from) {
    return 0.0;
  }
  if (seconds < stand_from) {
    return Eased(kEaseInOut, (seconds - in_from) / fade.fade_in);
  }
  if (seconds < out_from) {
    return 1.0;
  }
  return 1.0 - Eased(kEaseInOut, (seconds - out_from) / fade.fade_out);
}

}  // namespace prvsly::boot
