/**
 * @file front_picture.hpp
 * @brief The picture the Control Board and its messages show in place of the
 *        NeXT's, with NeXTSTEP's arrow over it.
 *
 * The menu (`menu_run.hpp`) and the messages (`message_front.cpp`) draw into
 * one picture, which takes the NeXT's place on the display while either is
 * shown (`prvsly_picture_replace()` in `host/picture.h`). Its size is the
 * display's divided by a whole scale, from 800 by 600 to 1120 by 832
 * (`MenuArea()` in `menu_area.hpp`), so the display shows it sharp. The arrow
 * follows the mouse over it (`menu_pointer.hpp`), and a press of the left
 * button clicks at its tip. Only the emulator's thread touches it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_FRONT_FRONT_PICTURE_HPP_
#define PRVSLY_INTERFACE_F12_FRONT_FRONT_PICTURE_HPP_

#include "core/memory/heap_array.hpp"
#include "interface/f12/menu_area.hpp"
#include "interface/f12/menu_pointer.hpp"
#include "interface/nextstep/canvas.hpp"

#include <cstdint>
#include <optional>
#include <span>

namespace prvsly::f12 {

/** @brief What the mouse did in one look: the left button's step, and where the arrow's tip stands. */
struct MouseStep {
  ButtonStep step = ButtonStep::None;  ///< What the left button did; nothing by default.
  nextstep::Point tip{};               ///< The arrow's tip after the look, in the picture; the corner by default.
};

/** @brief The front end's picture, its arrow and the mouse's left button. */
class FrontPicture {
public:
  /**
   * @brief The picture's pixels, the memory for them taken the first time.
   * @return `kAreaWidthMax` by `kAreaHeightMax` of them, as many as the
   *         largest area holds, kept from one call to the next; empty where
   *         the memory isn't there, which the log hears.
   */
  std::span<std::uint16_t> Pixels();

  /**
   * @brief A canvas over the pixels, for drawing the picture anew, as large
   *        as `MenuArea()` makes it for the display as it is now. A size other
   *        than the last puts the arrow in its middle, and while the picture
   *        is shown shows it again at that size.
   * @return It; over nothing where the memory isn't there.
   */
  nextstep::Canvas Canvas();

  /**
   * @brief The picture's size, as the last `Canvas()` found it.
   * @return It; `kPictureWidth` by `kPictureHeight` before the first.
   */
  [[nodiscard]] MenuSize Area() const { return m_Area; }

  /** @brief Shows the picture in place of the NeXT's, the desk's purple
   *         filling the screen around it, and forgets what the mouse did
   *         before: its movement is dropped, and a button held then clicks
   *         only once let go and pressed. Without the memory it does
   *         nothing. */
  void Show();

  /** @brief Shows the NeXT's picture again. */
  void Hide();

  /** @brief Draws the arrow over the picture, once it was drawn anew. */
  void DrawPointer();

  /**
   * @brief Moves the arrow as the mouse moved, and takes a press of the left
   *        button.
   * @return The pixel at the arrow's tip for a press; none without a mouse,
   *         after a move alone, and while the button is held.
   */
  std::optional<nextstep::Point> TakeClick();

  /**
   * @brief Moves the arrow as the mouse moved, and takes what the left button
   *        did: pressed, held while the pointer moved, or let go.
   * @return The button's step and the arrow's tip; no step without a mouse.
   */
  MouseStep TakeMouse();

  /** @brief Shows the picture as it stands at the display's next refresh,
   *         which paces the rounds of the menu and the messages. */
  static void Present();

private:
  /** @brief Shows the pixels of the area in place of the NeXT's picture,
   *         the desk's purple round them. */
  void Replace();

  /**
   * @brief The pixels the area covers, row after row of its width.
   * @return The first `m_Area.width` times `m_Area.height` of `Pixels()`;
   *         empty where the memory isn't there.
   */
  std::span<std::uint16_t> AreaPixels();

  /// The pixels, `kAreaWidthMax` by `kAreaHeightMax` once first asked for;
  /// empty before, and while there wasn't the memory.
  HeapArray<std::uint16_t> m_Pixels;
  /// The picture's size, as the last `Canvas()` found it; the mockup's
  /// `kPictureWidth` by `kPictureHeight` before the first.
  MenuSize m_Area{.width = kPictureWidth, .height = kPictureHeight};
  /// Whether the picture stands in place of the NeXT's, between `Show()` and
  /// `Hide()`; `false` at the start.
  bool m_bShown = false;
  /// The arrow, kept from one showing to the next; in the picture's middle
  /// at the start.
  Pointer m_Pointer;
  /// The left mouse button as the last look left it, so a click is its press
  /// and not its being held; up at the start.
  LeftButton m_Button;
};

/**
 * @brief The front end's one picture, which the menu and the messages share.
 * @return It.
 */
FrontPicture &ThePicture();

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_FRONT_FRONT_PICTURE_HPP_
