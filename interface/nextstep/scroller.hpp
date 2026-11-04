/**
 * @file scroller.hpp
 * @brief A scroller of the kit: NeXT's bar down the left of a view, with a
 *        knob sized by how much of the content shows and both arrows at the
 *        foot.
 *
 * As the admin draws `nx-scroller` (`design/kit/scroller.css` and
 * `design/kit/scroller.js`), as NeXTSTEP 3.3 draws its scrollers: the sunken
 * edge round the whole, its inner line along the top and left in sight, and the
 * bar inside it with the frame line against the view. The bar is a face
 * `kit::kScrollerFace` across in a light gray line, holding the checkered
 * trough and, while the content runs past the view, the knob and the two arrow
 * buttons, the light line between them. The knob is as long as the trough's
 * share the view shows of the content, never shorter than `kit::kSmallestKnob`,
 * and stands at the share of its travel the view is scrolled by. Every measure
 * is one of the kit's tokens (`prvsly_kit_tokens.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_NEXTSTEP_SCROLLER_HPP_
#define PRVSLY_INTERFACE_NEXTSTEP_SCROLLER_HPP_

#include "interface/nextstep/canvas.hpp"

#include <cstdint>

namespace prvsly::nextstep {

/** @brief What a scroller's view holds and how far it is scrolled. */
struct ScrollerView {
  /// The content's height in pixels, from `0`; `0` by default. One no
  /// taller than the view leaves the bar an empty trough.
  int content = 0;
  /// How far the content is scrolled up, from `0`, the default, to the
  /// content less the view.
  int scrolled = 0;
};

/** @brief Which way a scroller's bar runs. */
enum class BarWay : std::uint8_t {
  Down,    ///< Down the left of a view, its up and down arrows at its foot; the default.
  Across,  ///< Along the foot of a view, its left and right arrows at its right end.
};

/** @brief What a bar's face shows. */
struct BarFace {
  BarWay way = BarWay::Down;  ///< Which way it runs; down by default.
  /// How much there is to show along the bar, in pixels, from `0`; `0` by
  /// default. No more than `showing` leaves the face an empty trough.
  int content = 0;
  int showing = 0;   ///< How much of it the view shows, from `0`; `0` by default.
  /// How far it is scrolled, from `0`, the default, to `content` less
  /// `showing`.
  int scrolled = 0;
};

/** @brief An arrow button of a bar's face. */
enum class BarArrow : std::uint8_t {
  None,     ///< No arrow: a pixel elsewhere on the face. The default.
  Back,     ///< The first arrow: up for a bar down the view, left for one along its foot.
  Forward,  ///< The second arrow: down, or right.
};

/**
 * @brief Draws a bar's face, `kit::kScrollerFace` across: the checkered
 *        trough, and while there is more to show than shows, the knob in it
 *        and both arrow buttons at its far end, a light line before each.
 *
 * The knob is as long as the trough's share the view shows of the content,
 * never shorter than `kit::kSmallestKnob`, and stands at the share of its
 * travel the view is scrolled by, as `kit/scroller.js` places it.
 *
 * @param canvas Where; what falls outside it is left out.
 * @param face The face, inside the bar's light line.
 * @param bar What it shows.
 */
void DrawBarFace(Canvas &canvas, const Rect &face, const BarFace &bar);

/**
 * @brief Which arrow button a pixel of a bar's face lies in.
 * @param face The face, as `DrawBarFace()` takes it.
 * @param bar What it shows; a bar whose content fits its view has no arrows.
 * @param pixel The pixel.
 * @return The arrow; none for a pixel in no arrow button or a bar without arrows.
 */
[[nodiscard]] BarArrow BarArrowAt(const Rect &face, const BarFace &bar, Point pixel);

/**
 * @brief Where a scroller's view is, which its content is drawn into.
 * @param box The scroller, as `DrawScroller()` takes it.
 * @return The rectangle right of the bar and inside the edge.
 */
[[nodiscard]] Rect ScrollerContent(const Rect &box);

/**
 * @brief Which arrow button of a scroller's bar a pixel lies in.
 * @param box The scroller, as `DrawScroller()` takes it.
 * @param view What the view holds and how far it is scrolled.
 * @param pixel The pixel.
 * @return The arrow; none for a pixel in no arrow button.
 */
[[nodiscard]] BarArrow ScrollerArrowAt(const Rect &box, const ScrollerView &view, Point pixel);

/**
 * @brief Draws a scroller's edge and bar; its content is drawn into
 *        `ScrollerContent()`.
 * @param canvas Where; what falls outside it is left out.
 * @param box The scroller, its edge on its outermost pixels.
 * @param view What the view holds and how far it is scrolled.
 */
void DrawScroller(Canvas &canvas, const Rect &box, const ScrollerView &view);

}  // namespace prvsly::nextstep

#endif  // PRVSLY_INTERFACE_NEXTSTEP_SCROLLER_HPP_
