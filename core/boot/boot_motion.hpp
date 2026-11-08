/**
 * @file boot_motion.hpp
 * @brief Where the boot screen's board stands at a time, how long its speed
 *        streaks are, and how much of the board and the wordmark shows.
 *
 * The boot screen shows the board the Pi is and the wordmark under it while
 * the NeXT starts behind them (P111). phranck set its motion on the mockup
 * (`docs/f12-mockup/boot.html`) on November 1, 2026: animated, the board
 * flies in from the left along CSS's ease-out, glides past the middle for
 * the time set and flies out to the right along CSS's ease-in, its streaks
 * as long as it is fast and the wordmark coming and going with the flights;
 * still, the board and the wordmark stand above the vertical middle and come
 * and go over the same times. Each flight is the glide's speed plus an eased
 * share of the rest of its way, so it meets the glide at the glide's speed and the
 * board never jerks. The page and this compute the same, so what phranck
 * judged there is what the kernel draws (`interface/boot/`).
 *
 * Knows nothing of a board or a screen beyond their widths, so
 * `boot_motion_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_BOOT_BOOT_MOTION_HPP_
#define PRVSLY_CORE_BOOT_BOOT_MOTION_HPP_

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

/// CSS's `ease-out`, `cubic-bezier(0, 0, 0.58, 1)`: fast at first and slowing
/// down to a stop. The board flies in along it.
inline constexpr Easing kEaseOut{.x1 = 0.0, .y1 = 0.0, .x2 = 0.58, .y2 = 1.0};
/// CSS's `ease-in`, `cubic-bezier(0.42, 0, 1, 1)`: from a stop, speeding up.
/// The board flies out along it.
inline constexpr Easing kEaseIn{.x1 = 0.42, .y1 = 0.0, .x2 = 1.0, .y2 = 1.0};

/**
 * @brief The progress an easing function gives at a share of the time.
 * @param easing The function; control points' times outside `0` to `1`
 *        are taken to the nearer end.
 * @param share The share of the time, `0` to `1`; a share outside is taken
 *        to the nearer end.
 * @return The progress: `0` at `0`, `1` at `1`, and between as the curve
 *         runs, found on it far finer than a pixel.
 */
[[nodiscard]] double Eased(const Easing &easing, double share);

/// How long the board flies in, in seconds: `0.25` (phranck on the mockup).
inline constexpr double kFlyInSeconds = 0.25;
/// How long it flies out: `0.25` seconds.
inline constexpr double kFlyOutSeconds = 0.25;
/// How far either side of the middle the board glides, in pixels: `60`.
inline constexpr double kGlidePixels = 60.0;
/// The streaks are as long as the way the board covers in this time beyond
/// the glide's speed: `0.1` seconds, as a camera's exposure smears it.
inline constexpr double kStreakSeconds = 0.1;

/**
 * @brief How the boot screen moves. The defaults are phranck's.
 */
struct Motion {
  /// How long the board glides past the middle, or stands still, in
  /// seconds; `boot_screen_time` (`prvsly_boot_screen_time()`). From
  /// `PRVSLY_BOOT_SCREEN_TIME_MIN` up; `PRVSLY_SETTING_BOOT_SCREEN_TIME_DEFAULT`,
  /// `3.5`, by default.
  double time = PRVSLY_SETTING_BOOT_SCREEN_TIME_DEFAULT;
  /// How long it flies in, and the board and the wordmark come in, in
  /// seconds, above `0`; `kFlyInSeconds` by default.
  double fly_in = kFlyInSeconds;
  /// How long it flies out, and they go, in seconds, above `0`;
  /// `kFlyOutSeconds` by default.
  double fly_out = kFlyOutSeconds;
  /// How far either side of the middle it glides, in pixels, from `0` up;
  /// `kGlidePixels` by default.
  double glide = kGlidePixels;
  /// The time whose way the streaks are as long as, in seconds, from `0`
  /// up; `kStreakSeconds` by default.
  double streak = kStreakSeconds;
};

/**
 * @brief The screen and the board, as wide as the boot screen needs them.
 */
struct Stage {
  int screen_width = 0;  ///< The screen's columns, from `1` up; `0` by default, which shows nothing.
  int board_width = 0;   ///< The board's columns, from `1` up; `0` by default, which shows nothing.
  int reach = 0;         ///< The streaks' whole length in columns, from `0` up; `0` by default, no streaks.
};

/**
 * @brief One frame of the boot screen.
 */
struct Frame {
  /// The board's left column on the screen, any: below `0` it stands partly
  /// or wholly off the left edge; `0` by default.
  int board_left = 0;
  /// How many columns of streaks stand left of the board, `0` to the stage's
  /// `reach`; `0`, none, by default.
  int streak = 0;
  /// How much of the board shows, `0`, none, to `1`, all; `1` by default.
  double board_shown = 1.0;
  /// How much of the wordmark shows, likewise; `1` by default.
  double wordmark_shown = 1.0;
};

/**
 * @brief How long the boot screen stands, coming in and going included.
 * @param motion How it moves.
 * @return In seconds: `motion.fly_in`, `motion.time` and `motion.fly_out`
 *         together, the same still and animated.
 */
[[nodiscard]] double Duration(const Motion &motion);

/**
 * @brief The boot screen at a time.
 * @param kind What it shows: none, the board standing, or the board flying
 *        past (`prvsly_boot_screen()`).
 * @param seconds The time since its first frame, from `0` up.
 * @param motion How it moves; times above `0` are needed for a frame.
 * @param stage How wide the screen, the board and its streaks are; sides
 *        from `1` up are needed for a frame.
 * @return The frame, or none: for `PRVSLY_BOOT_NONE`, once `Duration()` has
 *         passed, and for a time below `0`, a motion or a stage that can't
 *         be shown.
 */
[[nodiscard]] std::optional<Frame> FrameAt(enum prvsly_boot_screen kind, double seconds, const Motion &motion,
                                           const Stage &stage);

}  // namespace prvsly::boot

#endif  // PRVSLY_CORE_BOOT_BOOT_MOTION_HPP_
