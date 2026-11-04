/**
 * @file source_picture.hpp
 * @brief The emulator's picture as the video layer reads it.
 *
 * The emulator draws RGB565 into a buffer the video layer gives it
 * (`Pi4Video::Allocate()` in `boards/raspberry-pi/picture/video_output.cpp`);
 * the part of it shown is the view. The direct display draws the view
 * through `FrameShadow` (`frame_shadow.hpp`), and the firmware's framebuffer
 * scales it itself (`FramebufferScreen::DrawSharp` in
 * `boards/raspberry-pi/picture/framebuffer_screen.cpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PICTURE_SOURCE_PICTURE_HPP_
#define PRVSLY_CORE_PICTURE_SOURCE_PICTURE_HPP_

#include <cstddef>
#include <cstdint>
#include <span>

namespace av {

/**
 * @brief The part of the emulator's picture that is shown.
 *
 * The Pi's picture takes it from the emulator's view, refusing one that
 * starts left of or above the picture or is empty (`Pi4Video::SetView`).
 * Its size decides the HVS plane's source and the framebuffer's scaling.
 */
struct ViewRect {
  unsigned left = 0;             ///< Its first column, from `0`; `0` by default.
  unsigned top = 0;              ///< Its first line, from `0`; `0` by default.
  unsigned width = 0;            ///< Its columns, from `0`; `0` by default.
  unsigned height = 0;           ///< Its lines, from `0`; `0` by default.
};

/** @brief The emulator's picture and the part of it shown. */
struct SourcePicture {
  /// RGB565, line after line, the emulator's buffer; empty by default.
  std::span<const std::uint16_t> pixels;
  /// Pixels from one line to the next, the width the emulator asked for;
  /// `0` by default.
  unsigned pitch = 0;
  /// The part shown, inside the picture; all `0` by default.
  ViewRect view;

  /**
   * @brief One line of the view.
   * @param line The view's line, from `0` to `view.height - 1`.
   * @return Its `view.width` pixels.
   */
  [[nodiscard]] std::span<const std::uint16_t> ViewLine(unsigned line) const {
    return pixels.subspan(std::size_t{view.top + line} * pitch + view.left, view.width);
  }
};

}  // namespace av

#endif  // PRVSLY_CORE_PICTURE_SOURCE_PICTURE_HPP_
