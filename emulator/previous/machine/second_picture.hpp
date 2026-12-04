/**
 * @file second_picture.hpp
 * @brief What the second display shows: the cube's own display, or the
 *        notice that the NeXT has one display.
 *
 * A Pi 5 has two HDMI ports. A NeXTcube whose NeXTdimension's picture is the
 * console has a second screen, the cube's MegaPixel Display, and the second
 * display shows it. Every other NeXT has one screen, and the second display
 * shows a black picture with two centered lines saying so
 * (`prvsly_front_draw_second_notice()` in `front_calls.h`). The front end
 * asks this once a frame (`emulator/previous/machine/front_end.cpp`), from the
 * chosen machine alone, so a change of the machine in the menu changes what
 * the second display shows from the next frame on.
 *
 * Pure, the host tests (`second_picture_test.cpp`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_MACHINE_SECOND_PICTURE_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_MACHINE_SECOND_PICTURE_HPP_

#include <optional>

namespace prvsly::machine {

/** @brief What the second display shows. */
enum class SecondPicture {
  /// The cube's own MegaPixel Display, beside a NeXTdimension's picture.
  Cube,
  /// The notice that the NeXT has one display.
  Notice,
};

/**
 * @brief What the second display shows for the chosen machine.
 * @param dimension_shown Whether a NeXTdimension's picture is the console
 *        (`prvsly_next_dimension_shown()`), which the machine's settings make
 *        it wherever the cube has a NeXTdimension.
 * @return `SecondPicture::Cube` with @p dimension_shown; `SecondPicture::Notice`
 *         otherwise.
 */
[[nodiscard]] constexpr SecondPicture SecondPictureOf(bool dimension_shown) {
  return dimension_shown ? SecondPicture::Cube : SecondPicture::Notice;
}

/** @brief What the front end does to the second display's buffer at a frame. */
struct SecondStep {
  /// Whether the cube's display is copied into it
  /// (`prvsly_next_cube_screen_copy()`); `false` by default.
  bool copy_cube = false;
  /// With `copy_cube`, whether all of it is copied rather than what changed;
  /// `false` by default.
  bool copy_whole = false;
  /// Whether the notice is drawn into it; `false` by default.
  bool draw_notice = false;
  /// What the buffer holds after the step, kept for the next frame;
  /// `std::nullopt`, by default, while the second display is not shown.
  std::optional<SecondPicture> drawn{};
};

/**
 * @brief What the front end does to the second display's buffer at a frame.
 *
 * Nothing while the second display is not shown, so a NeXT without one
 * costs nothing. The notice is drawn once, as the display is shown anew or
 * after the cube's display. The cube's display is copied each frame, whole
 * where it is shown anew or after the notice.
 *
 * @param shown Whether the board shows the second display
 *        (`prvsly_picture_second_shown()`).
 * @param drawn What the buffer held at the last frame, its `SecondStep::drawn`;
 *        `std::nullopt` before.
 * @param wanted What the second display is to show (`SecondPictureOf()`).
 * @return The step.
 */
[[nodiscard]] constexpr SecondStep SecondStepOf(bool shown, std::optional<SecondPicture> drawn,
                                                SecondPicture wanted) {
  if (!shown) {
    return {};
  }
  if (wanted == SecondPicture::Notice) {
    return {.draw_notice = drawn != SecondPicture::Notice, .drawn = wanted};
  }
  return {.copy_cube = true, .copy_whole = drawn != SecondPicture::Cube, .drawn = wanted};
}

}  // namespace prvsly::machine

#endif  // PRVSLY_EMULATOR_PREVIOUS_MACHINE_SECOND_PICTURE_HPP_
