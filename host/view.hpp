/**
 * @file view.hpp
 * @brief The part of the emulator's frame buffer that is shown.
 *
 * As `prvsly_picture_view()` (`host/picture.h`) gives it. On the Pi the
 * display shows it (`HostAv::SetView` in
 * `boards/raspberry-pi/kernel/host_av.hpp`, and `Pi4Video::SetView`), and the
 * admin's and a test build's pictures of the screen copy it
 * (`core/screenshot/screen_capture.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_HOST_VIEW_HPP_
#define PRVSLY_HOST_VIEW_HPP_

/**
 * @brief An area of the frame buffer and how wide it looks.
 *
 * The emulator gives the NeXT's whole screen, `0`, `0`, `1120` by `832`, or
 * the menu's area, `0`, `0`, `640` by `460`. The Pi's display leaves a view
 * with a negative edge or a side of `0` or less aside and keeps showing the
 * last one. The Pi sets the whole frame buffer, at its own width over its
 * height, as the view once it allocates the buffer (`Pi4Video::Allocate`).
 */
struct HostView {
  int left = 0;                  ///< Its left column, from `0`; `0` by default.
  int top = 0;                   ///< Its top row, from `0`; `0` by default.
  /// Its columns, more than `0`; `0`, no view, by default. The pictures of
  /// the screen have this width.
  int width = 0;
  /// Its rows, more than `0`; `0`, no view, by default. The pictures of
  /// the screen have this height.
  int height = 0;
  /// Its width over its height on the screen; `1.0`, square, by default.
  /// The Pi's display places the view at it (`av::PlaceView()`) and takes
  /// one that isn't a positive number as square. The pictures of the screen
  /// leave it aside.
  double aspect = 1.0;
};

#endif  // PRVSLY_HOST_VIEW_HPP_
