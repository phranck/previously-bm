/**
 * @file view_layout.hpp
 * @brief Where the emulator's view goes on the screen.
 *
 * The picture is as large as the screen takes at its aspect, with square
 * pixels: the side that reaches the screen's edge first fills it (times
 * the scale option), the other follows the aspect, and the picture is
 * centred. On the HVS the picture takes that size exactly. In the
 * firmware's framebuffer, where the ARM repeats lines, it takes the
 * largest whole multiple of the view's height, so every emulated line is
 * the same number of display lines. On a screen smaller than the view the
 * picture is shrunk to fit. The firmware's framebuffer takes rows whose
 * start and width keep its writes aligned
 * (`boards/raspberry-pi/picture/device_memory.hpp`); the HVS takes any.
 *
 * The Pi's picture places the view on the HVS (`Pi4Video::SetViewKms` in
 * `boards/raspberry-pi/picture/video_output.cpp`) and in the firmware's
 * framebuffer (`FramebufferScreen::Place` in `framebuffer_screen.cpp`).
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_PICTURE_VIEW_LAYOUT_HPP_
#define PRVSLY_CORE_PICTURE_VIEW_LAYOUT_HPP_

#include "core/hdmi/video_modes.hpp"

namespace av {

/// Square: `1.0`, the aspect a picture without a usable one is placed at.
/// `PlaceView()` takes it for an aspect that isn't a positive number, and the
/// Pi's picture starts with it (`Pi4Video`'s `m_fAspect` in
/// `boards/raspberry-pi/picture/video_output.hpp`).
constexpr double kSquareAspect = 1.0;

/** @brief How large the picture is made. */
enum class PictureFit {
  /// The largest whole multiple of the view's height the screen takes: the
  /// ARM repeats lines. The firmware's framebuffer places the picture so,
  /// and it is `ViewRequest`'s default.
  WholeMultiples,
  /// As large as the screen takes: the HVS scales it. The direct display
  /// places the picture so.
  Fill,
};

/** @brief What is asked of the picture's place. */
struct ViewRequest {
  /// The emulated lines shown, from `0`; `0` by default, which asks for no
  /// whole multiple.
  unsigned view_height = 0;
  /// The picture's width over its height on the screen; `kSquareAspect` by
  /// default. The emulator passes the NeXT screen's aspect times the
  /// `aspect` setting (`PRVSLY_SETTING_ASPECT`, in
  /// `emulator/previous/machine/front_end.cpp`).
  double aspect = kSquareAspect;
  /// The share of the screen's height or width it fills, above `0.1` and up
  /// to `1.0`; any other value counts as `1.0` (`prvsly_scale()` in
  /// `core/settings/settings.h`), and so does the default. The Pi passes the
  /// `scale` setting (`HostAv::SetView` in
  /// `boards/raspberry-pi/kernel/host_av_pi4.cpp`).
  double scale = 1.0;
  /// How large the picture is made; `PictureFit::WholeMultiples` by default.
  PictureFit fit = PictureFit::WholeMultiples;
};

/** @brief Multiples the picture's width and left edge keep to, in pixels. */
struct Alignment {
  /// The width is a multiple of this, `1` or more; `1` by default, any
  /// width.
  unsigned width = 1;
  /// The left edge is a multiple of this, `1` or more; `1` by default, any
  /// left edge.
  unsigned left = 1;
};

/// The HVS shows a plane anywhere, at any width: `1` and `1`. The direct
/// display places the picture with it (`Pi4Video::SetViewKms`).
constexpr Alignment kHvsAlignment{};

/**
 * @brief How the firmware's framebuffer keeps rows aligned.
 * @param depth_bits The framebuffer's bits a pixel: `8`, `16` or `32`; less
 *        than `8` counts as one byte.
 * @return Widths of whole 16-byte pairs of stores and left edges on 8 bytes:
 *         a width of `16`, `8` or `4` pixels and a left edge of `8`, `4` or
 *         `2` pixels, for `8`, `16` and `32` bits.
 */
Alignment FramebufferAlignment(unsigned depth_bits);

/** @brief Where the picture goes on the screen. */
struct Placement {
  unsigned left = 0;             ///< Its left edge, in the screen's pixels; `0` by default.
  unsigned top = 0;              ///< Its top edge, in the screen's lines; `0` by default.
  unsigned width = 0;            ///< Its width, in pixels; `0` by default.
  unsigned height = 0;           ///< Its height, in lines; `0` by default.
  /// `true` if its height is a whole multiple of the view's, so nearest
  /// neighbour shows every emulated line as the same number of display
  /// lines; `false` otherwise, for a view height of `0`, and by default. The
  /// direct display then scales sharp (`PictureLayout::nearest`).
  bool whole_multiple = false;
};

/**
 * @brief Places the view on the screen.
 * @param screen The screen's size: the HVS's mode for the direct display,
 *        the framebuffer's size for the firmware's.
 * @param request The view's height, aspect, scale and how large the
 *        picture is made; an aspect that isn't a positive number counts as
 *        `kSquareAspect`.
 * @param alignment What the width and the left edge keep to.
 * @return The picture's place, at least one pixel wide and high, inside
 *         the screen.
 */
Placement PlaceView(const kms::Size &screen, const ViewRequest &request, const Alignment &alignment);

/** @brief A picture in place of the emulator's, with a border round it that
 *         fills the screen. */
struct Bordered {
  kms::Size size{};    ///< The picture with its border; none by default.
  unsigned left = 0;   ///< The picture's left edge in it; `0` by default.
  unsigned top = 0;    ///< The picture's top edge in it; `0` by default.
};

/**
 * @brief How large a picture shown in place of the emulator's is made with its
 *        border, so that at the largest whole multiple of its size the screen
 *        takes it fills the screen.
 *
 * The Pi shows the bordered picture as it showed the picture alone, sharp at
 * that multiple (`Pi4Video::SetReplacement()` in
 * `boards/raspberry-pi/picture/video_output.hpp`), so the border reaches the
 * screen's edges, short of them by fewer lines and columns than the multiple
 * where the screen's size isn't a multiple of it.
 *
 * @param screen The screen's size.
 * @param picture The picture's size; one without width or height is bordered
 *        by nothing.
 * @return The screen's size divided by the largest whole multiple of the
 *         picture's it takes, and never smaller than the picture, the picture
 *         in its middle; a screen smaller than the picture gives the picture
 *         alone.
 */
Bordered BorderPicture(const kms::Size &screen, const kms::Size &picture);

}  // namespace av

#endif  // PRVSLY_CORE_PICTURE_VIEW_LAYOUT_HPP_
