/**
 * @file menu_pointer.hpp
 * @brief The Control Board's pointer: NeXTSTEP's own arrow, moved by the mouse
 *        inside the menu's picture, whatever size `MenuArea()` gives it, and
 *        drawn over it.
 *
 * The arrow is the one NeXTSTEP 3.3 draws, cut pixel for pixel out of its
 * screen on a Raspberry Pi 5 on October 31, 2026: 11 by 16, black with a
 * yellow edge. The yellow distinguishes the menu's pointer from NeXTSTEP's.
 * A click counts at
 * its tip, its first black pixel. It lies over the picture like a sprite:
 * the pixels under it are kept and put back before it moves, so a move
 * draws the arrow's pixels and not the picture.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_MENU_POINTER_HPP_
#define PRVSLY_INTERFACE_F12_MENU_POINTER_HPP_

#include "interface/f12/menu_area.hpp"
#include "interface/f12/menu_layout.hpp"
#include "interface/nextstep/canvas.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly::f12 {

/// The arrow's width: `11` pixels.
constexpr int kArrowWidth = 11;
/// Its height: `16` rows.
constexpr int kArrowHeight = 16;
/// The pointer edge's yellow, as `0xRRGGBB`: `#ffd600`.
inline constexpr std::uint32_t kPointerEdgeRgb = 0xFFD600U;

/** @brief What the mouse's left button did since the last look. */
enum class ButtonStep : std::uint8_t {
  None,      ///< Nothing: up and left up, or held with the pointer standing still. The default.
  Pressed,   ///< It went down: a click, and the start of a drag.
  Dragged,   ///< It stayed down while the pointer moved.
  Released,  ///< It came up, which ends a drag wherever the pointer is.
};

/** @brief The mouse's left button as the menu follows it: down or up, and what changed. */
class LeftButton {
public:
  /**
   * @brief Takes the button as it was found, without a step: what it did
   *        before the menu was shown was the NeXT's or another picture's, and
   *        a button held clicks only once let go and pressed.
   * @param down Whether it is down.
   */
  void Reset(bool down) { m_bDown = down; }

  /**
   * @brief Takes one look at the button.
   * @param down Whether it is down now.
   * @param moved Whether the pointer moved since the last look.
   * @return `Pressed` for down after up, `Dragged` for down after down with
   *         the pointer moved, `Released` for up after down, `None` otherwise.
   */
  ButtonStep Take(bool down, bool moved);

private:
  bool m_bDown = false;  ///< Whether it was down at the last look; `false` at the start.
};

/** @brief The menu's pointer: where its tip stands, and the arrow drawn there. */
class Pointer {
public:
  /**
   * @brief Takes the size of the picture the arrow moves in. A size other
   *        than the one before puts the tip at the new picture's middle and
   *        forgets the arrow drawn, as that picture is drawn anew.
   * @param area The picture's size, from `MenuArea()` (`menu_area.hpp`).
   */
  void SetArea(MenuSize area);

  /**
   * @brief Puts the tip at a pixel.
   * @param tip The pixel, any; one outside the picture is taken to its
   *        nearest edge.
   */
  void MoveTo(nextstep::Point tip);

  /**
   * @brief Moves the tip as the mouse moved: one count a pixel.
   * @param right The movement rightwards, negative leftwards.
   * @param down The movement downwards, negative upwards.
   */
  void MoveBy(int right, int down);

  /**
   * @brief Where a click counts.
   * @return The tip's pixel, inside the picture; its middle at the start.
   */
  [[nodiscard]] nextstep::Point Tip() const { return m_Tip; }

  /**
   * @brief Draws the arrow at the tip over the menu's picture, keeping the
   *        pixels it covers. After the picture is drawn anew, the arrow is
   *        drawn again with this, without `Erase()`.
   * @param picture The picture, as large as the size `SetArea()` gave,
   *        row after row; its part under the arrow outside it is left out.
   */
  void Draw(std::span<std::uint16_t> picture);

  /**
   * @brief Puts back the pixels the arrow covered; nothing while it isn't
   *        drawn. The picture under it has to be as `Draw()` left it.
   * @param picture The picture `Draw()` drew the arrow over.
   */
  void Erase(std::span<std::uint16_t> picture);

private:
  /**
   * @brief The index of a pixel of the picture.
   * @param column Its column, inside the picture.
   * @param row Its row, inside the picture.
   * @return Its place in the picture's pixels.
   */
  [[nodiscard]] std::size_t PixelIndex(int column, int row) const;

  /**
   * @brief Whether a pixel lies in the picture.
   * @param column Its column.
   * @param row Its row.
   * @return `true` inside the picture.
   */
  [[nodiscard]] bool InPicture(int column, int row) const;

  /// The picture's size; the mockup's `kPictureWidth` by `kPictureHeight`
  /// until `SetArea()` gives another.
  MenuSize m_Area{.width = kPictureWidth, .height = kPictureHeight};
  /// The tip, in the picture; its middle at the start.
  nextstep::Point m_Tip{.column = kPictureWidth / 2, .row = kPictureHeight / 2};
  /// Where the arrow's top left was drawn; the picture's corner at the start.
  nextstep::Point m_Drawn{};
  /// Whether the arrow is drawn and `m_Under` holds what it covers; `false`
  /// at the start and after `Erase()`.
  bool m_bDrawn = false;
  /// The pixels the arrow's rectangle covers, row after row; black at the
  /// start.
  std::array<std::uint16_t, static_cast<std::size_t>(kArrowWidth) * kArrowHeight> m_Under{};
};

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_MENU_POINTER_HPP_
