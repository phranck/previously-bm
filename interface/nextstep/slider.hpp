/**
 * @file slider.hpp
 * @brief A slider of the kit: a knob in a trough on a scale of steps, the
 *        ticks over it and its unit beside it.
 *
 * As the admin draws `nx-slider` (`design/kit/slider.css` and
 * `design/kit/slider.js`): the unit at the left in the small dark type, the
 * gap, and the scale taking the rest, its ticks over the checkered trough in
 * its slot, each a figure and a short line standing over the middle of the
 * knob as it stands on that step, the chosen figure black. The knob is
 * NeXTSTEP's own picture of two raised halves (`kit::kSliderKnob`), standing
 * on its step's share of the room it travels. Every measure is one of the
 * kit's tokens (`prvsly_kit_tokens.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_NEXTSTEP_SLIDER_HPP_
#define PRVSLY_INTERFACE_NEXTSTEP_SLIDER_HPP_

#include "interface/nextstep/canvas.hpp"

#include <cstddef>
#include <span>
#include <string_view>

namespace prvsly::nextstep {

/** @brief A slider as it stands. */
struct SliderView {
  /// Each step's figure, UTF-8, in the order the steps sit on the scale; an
  /// empty one stands as a line without a figure. One step or none is a
  /// reading rather than a choice: no ticks, and the knob at the start. None
  /// by default.
  std::span<const std::string_view> ticks{};
  /// The step the knob stands on, from `0`; `0` by default. One past the
  /// last stands on the last.
  std::size_t at = 0;
  /// What the figures are counted in, UTF-8, such as `"MB"`; empty, the
  /// default, for none.
  std::string_view unit{};
  /// Whether the keyboard is at it, which draws the ring round the trough;
  /// `false` by default.
  bool focused = false;
  /// Whether it can't be used now, as `nx-slider[disabled]`: the trough
  /// light gray rather than checkered, and every figure dark gray, the chosen
  /// one too; `false`, usable, by default.
  bool disabled = false;
};

/**
 * @brief How tall a slider is drawn: the same for every slider.
 * @return Its pixels down: the ticks' line, the gap and the trough, `30`.
 */
[[nodiscard]] int SliderHeight();

/**
 * @brief Draws a slider.
 * @param canvas Where; what falls outside it is left out.
 * @param box The slider, `SliderHeight()` tall, as wide as it is laid out.
 * @param slider The slider.
 */
void DrawSlider(Canvas &canvas, const Rect &box, const SliderView &slider);

/**
 * @brief The step whose tick stands nearest a column, where a click on the
 *        slider puts its knob.
 * @param box The slider, as `DrawSlider()` draws it.
 * @param slider The slider; only its ticks and its unit place the steps.
 * @param column The column clicked, any: left of the first tick is the first
 *        step, right of the last the last.
 * @return The step, from `0`; `0` for a slider of one step or none.
 */
[[nodiscard]] std::size_t SliderStepAt(const Rect &box, const SliderView &slider, float column);

}  // namespace prvsly::nextstep

#endif  // PRVSLY_INTERFACE_NEXTSTEP_SLIDER_HPP_
