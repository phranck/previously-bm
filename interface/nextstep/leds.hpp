/**
 * @file leds.hpp
 * @brief The kit's lamps: a row of them lighting from the left for a share
 *        (`nx-leds`), and a chart of them, a column a reading (`nx-chart`),
 *        each on a sunken black field.
 *
 * How many lamps a share lights, which color each lamp takes and where a
 * chart's top stands follow `admin/interface/nextstep.js`, and its numbers
 * come out of it (`prvsly_kit_meters.hpp`, `scripts/build/kit_meters.py`).
 * The colors are `design/kit/leds.css`'s (`prvsly_kit_tokens.hpp`). A lit
 * lamp glows one pixel's blur into the field, in the pixels WebKit draws
 * `box-shadow: 0 0 1px` with. Where each lamp stands is the caller's, out of
 * the mockup as WebKit lays it out. Knows nothing of a board, so
 * `leds_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_NEXTSTEP_LEDS_HPP_
#define PRVSLY_INTERFACE_NEXTSTEP_LEDS_HPP_

#include "interface/nextstep/canvas.hpp"

#include "prvsly_kit_tokens.hpp"

#include <cstdint>
#include <limits>
#include <optional>
#include <span>

namespace prvsly::nextstep {

/** @brief How one lamp looks. */
struct Lamp {
  /// Whether it is lit, which makes it glow; `false`, dark, by default.
  bool lit = false;
  /// Its own color, `0xRRGGBB`: `kit::kLampDark`, the default, while dark,
  /// and a green, `kit::kLampWarm` or `kit::kLampHot` while lit.
  std::uint32_t core = kit::kLampDark;
  /// The color it glows in while lit, `0xRRGGBB`: its own for a green one,
  /// `kit::kWarm` for an orange one, `kit::kHot` for a red one; black, the
  /// default, for a dark one, which does not glow.
  std::uint32_t glow = kit::kBlack;
};

/** @brief What the values of a chart's lamps stand for. */
struct ChartScale {
  /// The value the top of the field stands for, `ChartTop()`; above `0` for
  /// any lamp to light. `0` by default, which lights none.
  double top = 0.0;
  /// The value above which a lamp is orange, above `0`; infinity by default,
  /// which leaves every lamp at the darker green.
  double warm = std::numeric_limits<double>::infinity();
  /// The value above which a lamp is red; infinity by default, never.
  double hot = std::numeric_limits<double>::infinity();
};

/**
 * @brief The green of a lamp so far along the green part of a row or a
 *        column, as `leds.css` mixes `--lamp-live` into `--lamp-live-start`.
 * @param along From `0`, the darker green `kit::kLampLiveStart`, to `1`, the
 *        paler `kit::kLampLive`; a value past either end is held to it.
 * @return The green, `0xRRGGBB`, each channel rounded to the nearest.
 */
[[nodiscard]] std::uint32_t GreenAlong(double along);

/**
 * @brief How many lamps of a row a share lights, as `NxLeds.draw()` counts.
 * @param share How full what the row measures is, from `0` to `1`; a share
 *        past either end lights all of the row or none of it.
 * @param count The row's lamps, `kit::kLedsInARow` in the kit's row.
 * @return The lamps lit from the left, the share of @p count rounded to the
 *         nearest and a half up, from `0` to @p count.
 */
[[nodiscard]] int LitLamps(double share, int count);

/**
 * @brief How a lamp of a row looks: its color by its place, as
 *        `NxLeds.connectedCallback()` gives it.
 * @param place The lamp, from `0` at the left.
 * @param count The row's lamps, from `1` up.
 * @param share How full what the row measures is, from `0` to `1`; it
 *        lights as many lamps from the left as `LitLamps()` counts.
 * @return Dark past those lit. Lit, orange from `kit::kLedsWarmFrom` of the
 *         row and red from `kit::kLedsHotFrom`, and before that green, paler
 *         as the lamp stands further along the green part.
 */
[[nodiscard]] Lamp RowLamp(int place, int count, double share);

/**
 * @brief The value the top of a chart that grows stands for, as
 *        `NxChart.top()` gives it with `grows` set.
 * @param history The readings in view; none where there was none.
 * @param floor The least the top stands for.
 * @return @p floor, or the highest reading rounded up where that is above it.
 */
[[nodiscard]] double ChartTop(std::span<const std::optional<double>> history, double floor);

/**
 * @brief How a lamp of a chart's column looks, as `NxChart.draw()` gives it.
 * @param place The lamp, from `0` at the bottom.
 * @param lamps The column's lamps, from `1` up; `kit::kChartLamps` in the
 *        kit's chart.
 * @param value The column's reading; none where there was none, which lights
 *        nothing.
 * @param scale What the values stand for.
 * @return Lit if it stands within the reading's share of the top, rounded to
 *         the nearest lamp. Red where the value it stands for is above
 *         `ChartScale::hot`, orange where it is above `ChartScale::warm`, and
 *         green otherwise, as far along the green as the value is of the warm
 *         one; dark while not lit.
 */
[[nodiscard]] Lamp ChartLamp(int place, int lamps, std::optional<double> value, const ChartScale &scale);

/**
 * @brief Draws the field a row or a chart of lamps stands in: black, in the
 *        kit's sunken edge.
 * @param canvas Where.
 * @param field The field, its edge on its outermost pixels.
 */
void DrawLampField(Canvas &canvas, const Rect &field);

/**
 * @brief Draws a lamp: its color over its box, and while it is lit its glow
 *        two pixels into what is round it, as WebKit blurs a one-pixel
 *        `box-shadow` there.
 * @param canvas Where, the field drawn already.
 * @param box The lamp's box.
 * @param lamp How it looks.
 */
void DrawLamp(Canvas &canvas, const Rect &box, const Lamp &lamp);

}  // namespace prvsly::nextstep

#endif  // PRVSLY_INTERFACE_NEXTSTEP_LEDS_HPP_
