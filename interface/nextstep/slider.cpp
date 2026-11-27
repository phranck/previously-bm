/**
 * @file slider.cpp
 * @brief A slider of the kit: see `slider.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/nextstep/slider.hpp"

#include "core/memory/span_at.hpp"
#include "interface/nextstep/edges.hpp"
#include "interface/nextstep/frame.hpp"
#include "interface/nextstep/pictures.hpp"
#include "interface/nextstep/text.hpp"
#include "interface/nextstep/trough.hpp"

#include "prvsly_kit_pictures.hpp"
#include "prvsly_kit_tokens.hpp"

#include <algorithm>
#include <cmath>

namespace prvsly::nextstep {

namespace {

/// The unit and the ticks' figures: the kit's small type, dark gray.
constexpr TextStyle kSmallStyle{.size = kit::kStatusSize, .color = kit::kDark};
/// Where the trough begins below the slider's top: the ticks' line and the gap.
constexpr int kTroughTop = kit::kStatusLine + kit::kTickGap;
/// The knob's width, to a fraction.
constexpr auto kKnob = static_cast<float>(kit::kSliderKnobWidth);

static_assert(kit::kSliderKnob.width == kit::kSliderKnobWidth, "the knob's picture is as wide as the kit lays the knob");
static_assert(kit::kSliderKnob.height == kit::kSliderHeight - (kSides * kit::kEdgeBorder),
              "the knob's picture fills the slot inside its line");

/** @brief Where a slider's scale lies across it, to a fraction. */
struct Scale {
  float left = 0.0F;   ///< Its left edge, past the unit and the gap; `0` by default.
  float width = 0.0F;  ///< Its width, what the unit and the gap leave; `0` by default.
};

/**
 * @brief Where a slider's scale lies: the unit at the left, the gap, and the
 *        scale taking the rest.
 * @param box The slider.
 * @param unit Its unit, UTF-8.
 * @return The scale.
 */
Scale ScaleOf(const Rect &box, std::string_view unit) {
  const float taken = TextWidth(unit, kSmallStyle) + static_cast<float>(kit::kSliderGap);
  return {.left = static_cast<float>(box.left) + taken, .width = static_cast<float>(box.width) - taken};
}

/**
 * @brief The middle of the knob standing on a step, where its tick stands:
 *        half a knob in, and the step's share of the scale less the knob.
 * @param scale The scale.
 * @param step The step, from `0`.
 * @param last The last step's number, more than `0`.
 * @return The column, to a fraction.
 */
float TickMiddle(const Scale &scale, std::size_t step, float last) {
  return scale.left + (kKnob / static_cast<float>(kSides)) + ((scale.width - kKnob) * static_cast<float>(step) / last);
}


/**
 * @brief Draws a slider's ticks: each step's figure, the chosen one black
 *        unless the slider is disabled, and its line down to the trough.
 *
 * The line is `kit::kTickLength` long and reaches one row into the trough's
 * top line, which the trough is drawn over afterwards, as WebKit paints the
 * kit's trough over the ticks before it.
 *
 * @param canvas Where; what falls outside it is left out.
 * @param box The slider.
 * @param scale Where its scale lies.
 * @param slider The slider, of more than one step.
 * @param at The step the knob stands on, from `0`, less than its steps.
 */
void DrawTicks(Canvas &canvas, const Rect &box, const Scale &scale, const SliderView &slider, std::size_t at) {
  const std::size_t steps = slider.ticks.size();
  const auto last = static_cast<float>(steps - 1);
  const int baseline = BaselineRow({.top = static_cast<float>(box.top), .height = kit::kStatusLine}, kSmallStyle);
  for (std::size_t index = 0; index < steps; ++index) {
    const float middle = TickMiddle(scale, index, last);
    const std::string_view figure = At(slider.ticks, index);
    const TextStyle style{.size = kSmallStyle.size, .color = index == at && !slider.disabled ? kit::kBlack : kit::kDark};
    DrawText(canvas, {.column = middle - (TextWidth(figure, style) / static_cast<float>(kSides)), .row = baseline}, figure, style);
    // The line stands at the middle put on a whole pixel, as the kit places
    // the tick that carries it.
    canvas.Fill({.left = static_cast<int>(std::lround(middle)), .top = box.top + kit::kStatusLine, .width = kit::kTickLine,
                 .height = kit::kTickLength},
                Color565(kit::kDark));
  }
}

}  // namespace

int SliderHeight() { return kTroughTop + kit::kSliderHeight; }

std::size_t SliderStepAt(const Rect &box, const SliderView &slider, float column) {
  const std::size_t steps = slider.ticks.size();
  if (steps <= 1) {
    return 0;
  }
  const Scale scale = ScaleOf(box, slider.unit);
  const auto last = static_cast<float>(steps - 1);
  const float first = TickMiddle(scale, 0, last);
  const float share = (column - first) / (TickMiddle(scale, steps - 1, last) - first);
  return static_cast<std::size_t>(std::lround(std::clamp(share, 0.0F, 1.0F) * last));
}

void DrawSlider(Canvas &canvas, const Rect &box, const SliderView &slider) {
  // The unit, at the foot of the slider on a line as tall as the trough.
  const int foot = box.top + box.height - kit::kSliderHeight;
  DrawText(canvas,
           {.column = static_cast<float>(box.left),
            .row = BaselineRow({.top = static_cast<float>(foot), .height = kit::kSliderHeight}, kSmallStyle)},
           slider.unit, kSmallStyle);

  const Scale scale = ScaleOf(box, slider.unit);
  const std::size_t steps = slider.ticks.size();
  const bool choosing = steps > 1;
  const std::size_t at = choosing ? std::min(slider.at, steps - 1) : 0;
  const auto last = static_cast<float>(choosing ? steps - 1 : 1);
  // Before the trough, so the trough's top line lies over the foot of each
  // tick's line.
  if (choosing) {
    DrawTicks(canvas, box, scale, slider, at);
  }

  const float scale_left = scale.left;
  const float scale_width = scale.width;
  const auto trough_left = static_cast<int>(std::lround(scale_left));
  const Rect trough{.left = trough_left,
                    .top = box.top + kTroughTop,
                    .width = static_cast<int>(std::lround(scale_left + scale_width)) - trough_left,
                    .height = kit::kSliderHeight};
  // Light gray while it can't be used, as NeXTSTEP's SliderCell fills a
  // disabled bar with NX_LTGRAY, and the checker's half gray otherwise, its
  // tiles starting where the kit starts them inside the slot's line.
  if (slider.disabled) {
    canvas.Fill(trough, Color565(kit::kLight));
  } else {
    FillTrough(canvas, trough,
               {.column = trough.left + kit::kEdgeBorder + kit::kSliderTroughPhase, .row = trough.top + kit::kEdgeBorder});
  }
  DrawEdge(canvas, trough, Edge::Slot);

  // The knob travels the slot inside its line less itself, its share of
  // that put on a whole pixel as the kit rounds the knob's travel.
  const float room = scale_width - static_cast<float>(kSides * kit::kEdgeBorder) - kKnob;
  DrawPicture(canvas,
              {.column = trough.left + kit::kEdgeBorder + static_cast<int>(std::lround(room * static_cast<float>(at) / last)),
               .row = trough.top + kit::kEdgeBorder},
              kit::kSliderKnob);

  if (slider.focused) {
    DrawFocusRing(canvas, trough);
  }
}

}  // namespace prvsly::nextstep
