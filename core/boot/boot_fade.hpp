/**
 * @file boot_fade.hpp
 * @brief How much of the boot screen's device and wordmark shows at a time.
 *
 * The boot screen shows the emulated NeXT and the wordmark on a gradient
 * while the NeXT starts behind them (#450). The gradient shows from its first
 * frame. After a delay the device and the wordmark fade in smoothly, stand,
 * and fade out again, and then the boot screen ends and the NeXT's picture
 * shows. Each fade runs along CSS's `ease-in-out`.
 *
 * Knows nothing of a screen, so `boot_fade_test.cpp` tests it on the host.
 *
 * `docs/f12-mockup/boot.html` fades the boot screen with the same times and
 * curve and names each constant it copies. That page is served on its own
 * and can't read this header, so a change here is made there as well.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_BOOT_BOOT_FADE_HPP_
#define PRVSLY_CORE_BOOT_BOOT_FADE_HPP_

#include "core/settings/settings.h"

#include <optional>

namespace prvsly::boot {

/**
 * @brief A cubic Bézier easing function, as CSS Easing Level 1, section
 *        2.2, defines one: the curve from `(0, 0)` to `(1, 1)` through two
 *        control points, read as the progress (y) at a share of the time
 *        (x). The defaults draw a straight line, which eases nothing.
 */
struct Easing {
  double x1 = 0.0;  ///< The first control point's share of the time, `0` to `1`; `0` by default.
  double y1 = 0.0;  ///< Its progress, any; `0` by default.
  double x2 = 1.0;  ///< The second control point's share of the time, `0` to `1`; `1` by default.
  double y2 = 1.0;  ///< Its progress, any; `1` by default.
};

/// CSS's `ease-in-out`, `cubic-bezier(0.42, 0, 0.58, 1)`: from a stop,
/// speeding up and slowing down to a stop. Both fades run along it.
inline constexpr Easing kEaseInOut{.x1 = 0.42, .y1 = 0.0, .x2 = 0.58, .y2 = 1.0};

/**
 * @brief The progress an easing function gives at a share of the time.
 * @param easing The function; control points' times outside `0` to `1`
 *        are taken to the nearer end.
 * @param share The share of the time, `0` to `1`; a share outside is taken
 *        to the nearer end.
 * @return The progress: `0` at `0`, `1` at `1`, and between as the curve
 *         runs, found on it far finer than a frame.
 */
[[nodiscard]] double Eased(const Easing &easing, double share);

/// How long the gradient shows alone before the device fades in, in
/// seconds: `0.5`.
inline constexpr double kDelaySeconds = 0.5;
/// How long the device and the wordmark fade in: `0.5` seconds.
inline constexpr double kFadeInSeconds = 0.5;
/// How long they stand whole where `boot_screen_seconds` names no time of its
/// own: `PRVSLY_SETTING_BOOT_SCREEN_SECONDS_DEFAULT`, `4.0` seconds
/// (`core/settings/settings.h`).
inline constexpr double kStandSeconds = static_cast<double>(PRVSLY_SETTING_BOOT_SCREEN_SECONDS_DEFAULT);
/// How long they fade out: `0.5` seconds. The four make `5.5` seconds.
inline constexpr double kFadeOutSeconds = 0.5;

/**
 * @brief The boot screen's times. The defaults are the times it runs with.
 */
struct Fade {
  /// The gradient alone, in seconds, from `0` up; `kDelaySeconds` by default.
  double delay = kDelaySeconds;
  /// The fade in, in seconds, above `0`; `kFadeInSeconds` by default.
  double fade_in = kFadeInSeconds;
  /// The device and the wordmark whole, in seconds, from `0` up;
  /// `kStandSeconds` by default.
  double stand = kStandSeconds;
  /// The fade out, in seconds, above `0`; `kFadeOutSeconds` by default.
  double fade_out = kFadeOutSeconds;
};

/**
 * @brief How long the boot screen stands, from its first frame to its end.
 * @param fade Its times.
 * @return In seconds: the four times together.
 */
[[nodiscard]] double Duration(const Fade &fade);

/**
 * @brief How much of the device and the wordmark shows at a time.
 * @param seconds The time since the boot screen's time started, any; before
 *        `0` it shows the gradient alone.
 * @param fade Its times; fades of `0` or less and a delay or a stand below
 *        `0` can't be shown.
 * @return `0`, none, to `1`, whole: `0` before and during the delay, eased up
 *         during the fade in, `1` while they stand, and eased down during the
 *         fade out. None once `Duration()` has passed, when the boot screen
 *         ends, and for times that can't be shown.
 */
[[nodiscard]] std::optional<double> ShownAt(double seconds, const Fade &fade);

}  // namespace prvsly::boot

#endif  // PRVSLY_CORE_BOOT_BOOT_FADE_HPP_
