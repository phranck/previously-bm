/**
 * @file frame.hpp
 * @brief The black lines the kit draws round things: the frame line round
 *        every window, panel and menu, and the ring round whatever the
 *        keyboard is at.
 *
 * `--frame-line`, `--focus-ring` and `--focus-gap` in
 * `design/kit/base.css` (`kit::kFrameLine`, `kit::kFocusRing`,
 * `kit::kFocusGap`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_NEXTSTEP_FRAME_HPP_
#define PRVSLY_INTERFACE_NEXTSTEP_FRAME_HPP_

#include "interface/nextstep/canvas.hpp"

namespace prvsly::nextstep {

/**
 * @brief Draws the frame line on a rectangle's outermost pixels, leaving
 *        what is inside as it is.
 * @param canvas Where; what falls outside it is left out.
 * @param frame The rectangle, any; one narrower or lower than two lines is
 *        all line.
 */
void DrawFrameLine(Canvas &canvas, const Rect &frame);

/**
 * @brief Draws the keyboard's ring round a rectangle, as CSS draws an
 *        `outline` with its offset: `kit::kFocusRing` wide, `kit::kFocusGap`
 *        clear of the rectangle on every side.
 * @param canvas Where; what falls outside it is left out.
 * @param around The rectangle the ring goes round, any.
 */
void DrawFocusRing(Canvas &canvas, const Rect &around);

}  // namespace prvsly::nextstep

#endif  // PRVSLY_INTERFACE_NEXTSTEP_FRAME_HPP_
