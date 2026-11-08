/**
 * @file boot_picture.hpp
 * @brief One frame of the boot screen drawn: black, the board's speed
 *        streaks, the board and the wordmark under it.
 *
 * The board stands a quarter of its height above the middle of the picture's
 * rows and moves across it as `core/boot/boot_motion.hpp` says; its streaks
 * are the left half of its trail (`core/boot/boot_trail.hpp`) squeezed to the
 * columns the frame gives them, ending where the board begins; the wordmark
 * stands centered under it, as phranck approved it on the mockup
 * (`docs/f12-mockup/boot.html`).
 * Knows nothing of a board or a screen, so `boot_picture_test.cpp` tests it
 * on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_BOOT_BOOT_PICTURE_HPP_
#define PRVSLY_INTERFACE_BOOT_BOOT_PICTURE_HPP_

#include "core/boot/boot_motion.hpp"
#include "interface/nextstep/canvas.hpp"

#include "prvsly_kit_pictures.hpp"

namespace prvsly::boot {

/// The rows between the board's last row and the wordmark's first: `28`, as
/// far as the line stood under the board in the boot picture Linux shows.
inline constexpr int kWordmarkGap = 28;

/**
 * @brief What the boot screen is drawn from. The pictures are the caller's
 *        and outlive every frame drawn from them.
 */
struct Scene {
  /// The board's drawing (`nextstep::BoardPicture()` at `BoardSize::Boot`);
  /// `nullptr`, none, by default, which draws nothing.
  const kit::Picture *board = nullptr;
  /// Its trail (`Trail()`), `kTrailWidths` times the board's width and as
  /// tall; `nullptr` by default, and a trail of another size, draw no
  /// streaks.
  const kit::Picture *trail = nullptr;
  /// The wordmark (`kit::kWordmarkX3`); `nullptr` by default draws none.
  const kit::Picture *wordmark = nullptr;
};

/**
 * @brief The row the board's top stands on.
 * @param canvas_height The picture's rows.
 * @param board_height The board's rows.
 * @return The row that puts the board a quarter of its height above the
 *         middle of the picture's rows, half a row rounding up.
 */
[[nodiscard]] int BoardTop(int canvas_height, int board_height);

/**
 * @brief Draws one frame of the boot screen over the whole canvas.
 * @param canvas Where; it is painted black first.
 * @param scene What it is drawn from.
 * @param frame The board's place, its streaks and how much of the board and
 *        of the wordmark shows (`FrameAt()`).
 */
void DrawFrame(nextstep::Canvas &canvas, const Scene &scene, const Frame &frame);

}  // namespace prvsly::boot

#endif  // PRVSLY_INTERFACE_BOOT_BOOT_PICTURE_HPP_
