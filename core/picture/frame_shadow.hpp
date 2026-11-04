/**
 * @file frame_shadow.hpp
 * @brief Drawing only the lines of the sharp picture that changed.
 *
 * On the HVS the sharp picture is the view in colour, as it is; the HVS
 * scales it. Each of the direct driver's two buffers keeps what it was
 * last given of the view, so a frame converts and writes only the lines
 * that changed since that buffer was drawn, and a buffer that already
 * shows the view as it is needs nothing. A big picture, the NeXT's
 * 1120x832, a million pixels, would otherwise be converted and written
 * out sixty times a second.
 *
 * The direct display keeps one (`KmsScreen` in
 * `boards/raspberry-pi/picture/kms_screen.hpp`).
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PICTURE_FRAME_SHADOW_HPP_
#define PRVSLY_CORE_PICTURE_FRAME_SHADOW_HPP_

#include "core/picture/source_picture.hpp"
#include "core/picture/picture.hpp"
#include "core/memory/heap_array.hpp"

#include <array>
#include <cstdint>
#include <span>

namespace av {

/** @brief What each of the direct driver's two buffers was last given of the view. */
class FrameShadow {
public:
  /// The direct driver's buffers: `2`, as `Frames::kBuffers` in
  /// `boards/raspberry-pi/display/frames.hpp`. A buffer's number counts
  /// modulo it.
  static constexpr unsigned kBuffers = 2;

  /**
   * @brief Forgets what the buffers hold, so each is drawn whole next.
   *
   * The direct display calls it when it lays the picture out again and
   * when it blanks the screen (`KmsScreen::ShowPicture`,
   * `KmsScreen::Blank`).
   */
  void Invalidate();

  /**
   * @brief Whether a buffer shows the view as it is now.
   * @param buffer The buffer, `0` or `1`; any other number counts modulo
   *        `2`. The direct display asks about the one on the screen.
   * @param source The emulator's picture.
   * @return `true` if it was drawn with the view as it is, and the Pi's
   *         picture then skips the frame unless it waits for the vertical
   *         blank (`Pi4Video::PresentKms`). `false` otherwise, also while
   *         there isn't the memory to keep the view.
   */
  bool Shows(unsigned buffer, const SourcePicture &source);

  /**
   * @brief Draws the lines that changed since a buffer was last drawn.
   * @param buffer The buffer, `0` or `1`; any other number counts modulo
   *        `2`.
   * @param source The emulator's picture.
   * @param target The buffer's pixels, `0xAARRGGBB`, at least the view's
   *        size at @p pitch.
   * @param pitch The buffer's pixels from one line to the next, at least the
   *        view's width.
   * @return The lines drawn, which `Frames::End` writes from the cache to
   *         memory; a `count` of `0` if nothing changed. Without the memory
   *         to keep the view, every line.
   */
  kms::LineRange Draw(unsigned buffer, const SourcePicture &source, std::span<std::uint32_t> target,
                      unsigned pitch);

private:
  /**
   * @brief Fits the kept views to the view's size; a new size forgets what
   *        the buffers hold.
   * @param view The view.
   * @return `true` if a view of that size is kept; `false` for an empty
   *         view, or if there isn't the memory, and nothing is kept then.
   */
  bool Fit(const ViewRect &view);

  /**
   * @brief One line of a kept view.
   * @param kept A buffer's kept view.
   * @param line The view's line, from `0` to `m_nHeight - 1`.
   * @return Its `m_nWidth` pixels.
   */
  [[nodiscard]] std::span<std::uint16_t> LineOf(std::span<std::uint16_t> kept, unsigned line) const;

  /// Each buffer's view, as last drawn, `m_nWidth` by `m_nHeight` pixels;
  /// empty at the start.
  std::array<prvsly::HeapArray<std::uint16_t>, kBuffers> m_Kept;
  /// `true` for a buffer whose kept view is what it shows; all `false` at
  /// the start and after `Invalidate()`.
  std::array<bool, kBuffers> m_Valid{};
  unsigned m_nWidth = 0;   ///< The kept views' width, from `0`; `0` at the start.
  unsigned m_nHeight = 0;  ///< Their height, from `0`; `0` at the start.
};

}  // namespace av

#endif  // PRVSLY_CORE_PICTURE_FRAME_SHADOW_HPP_
