/**
 * @file picture.hpp
 * @brief What the direct display drivers (`kms::Display`) are told about
 *        the picture, and what they hand back to draw it into.
 *
 * One interface for both boards, for
 * `boards/raspberry-pi/picture/video_output.cpp`. The double buffering that
 * takes them is `Frames` in `boards/raspberry-pi/display/frames.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PICTURE_PICTURE_HPP_
#define PRVSLY_CORE_PICTURE_PICTURE_HPP_

#include "core/hdmi/video_modes.hpp"

#include <cstdint>
#include <limits>
#include <span>

namespace kms {

/**
 * @brief How each frame is shown.
 *
 * The Pi's picture fills it in from `PlaceView()` (`Pi4Video::SetViewKms` in
 * `boards/raspberry-pi/picture/video_output.cpp`), and `Frames::SetPicture`
 * makes it the HVS plane, logging it.
 */
struct PictureLayout {
  /// The frame's pixels, the emulator's view; `0` by `0` by default. A width
  /// or height of `0` makes `Frames::SetPicture` show no picture. The
  /// buffers' pitch is its width rounded up to `16` pixels.
  Size source;
  /// Where it starts on the screen, from the left, in the mode's pixels;
  /// `0` by default.
  unsigned left = 0;
  /// Where it starts on the screen, from the top, in the mode's lines; `0`
  /// by default.
  unsigned top = 0;
  /// Its size on the screen, to which the HVS scales `source`; `0` by `0` by
  /// default.
  Size shown;
  /// `true` to scale sharp (nearest neighbour), `false`, the default, to
  /// scale smooth. The Pi's picture sets it when the shown height is a whole
  /// multiple of the view's. The HVS's scaler takes it (`PpfWord` in
  /// `boards/raspberry-pi/display/ppf.cpp`, and the kernel in each board's
  /// `hvs_output.cpp`), and the log says `"sharp"` or `"smooth"`.
  bool nearest = false;
};

/** @brief A buffer to draw a frame into. */
struct FrameTarget {
  /// Its `0xAARRGGBB` pixels, line after line; empty, the default, if there
  /// is no picture, and then nothing is drawn.
  std::span<std::uint32_t> pixels;
  /// Pixels from one line to the next, the source's width rounded up to
  /// `16`; `0` by default.
  unsigned pitch = 0;
};

/**
 * @brief The lines of a frame that were drawn; all of them by default.
 *
 * `Frames::End` writes these lines from the cache to memory before it shows
 * the buffer, so lines left out reach the screen only as they were.
 */
struct LineRange {
  /// The first line drawn, from `0`; `0` by default. Past the frame's last
  /// line, no line is written.
  unsigned first = 0;
  /// The lines drawn from `first` on; by default the largest `unsigned`,
  /// every line to the frame's end. `0` writes none: the buffer is shown as
  /// it is.
  unsigned count = std::numeric_limits<unsigned>::max();
};

}  // namespace kms

#endif  // PRVSLY_CORE_PICTURE_PICTURE_HPP_
