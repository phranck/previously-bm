/**
 * @file trough.hpp
 * @brief The checkered trough a scroller's knob and a slider's knob move in,
 *        and the dimple on either knob.
 *
 * The trough is `--trough` in `design/kit/base.css` (`kit::kTrough`), a
 * checker of the dark and the light gray two pixels on a side, which reads
 * as a gray halfway between them; the dimple is NeXTSTEP's own bitmap
 * (`kit::kDimple`), set where the kit sets it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_NEXTSTEP_TROUGH_HPP_
#define PRVSLY_INTERFACE_NEXTSTEP_TROUGH_HPP_

#include "interface/nextstep/canvas.hpp"

namespace prvsly::nextstep {

/**
 * @brief Fills a rectangle with the trough's checker.
 * @param canvas Where; what falls outside it is left out.
 * @param area The rectangle.
 * @param origin Where the checker's tiles begin, as CSS lays a background
 *        from its box's corner: the pixel there and every other one along
 *        a row and a column take the checker's second color.
 */
void FillTrough(Canvas &canvas, const Rect &area, Point origin);

/** @brief A knob as laid out, to fractions of a pixel, before it is put on pixels. */
struct KnobLayout {
  float left = 0.0F;    ///< Its left edge, any; `0` by default.
  float top = 0.0F;     ///< Its top edge, any; `0` by default.
  float width = 0.0F;   ///< Its width, from `0` up; `0` by default.
  float height = 0.0F;  ///< Its height, from `0` up; `0` by default.
};

/**
 * @brief Draws a raised knob, the window's gray in the raised edge, with the
 *        dimple in its middle.
 *
 * Its edges are put on the nearest pixels, and the dimple half its size up
 * and left of the middle of the knob as laid out, inside its border, as a
 * browser draws the kit's `::after` there.
 *
 * @param canvas Where; what falls outside it is left out.
 * @param knob The knob as laid out.
 * @param dimple Whether it carries the dimple, which a slider of one step
 *        leaves off.
 */
void DrawKnob(Canvas &canvas, const KnobLayout &knob, bool dimple);

}  // namespace prvsly::nextstep

#endif  // PRVSLY_INTERFACE_NEXTSTEP_TROUGH_HPP_
