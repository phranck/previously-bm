/**
 * @file leds.cpp
 * @brief The kit's lamps: see `leds.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/nextstep/leds.hpp"

#include "core/memory/span_at.hpp"
#include "interface/nextstep/edges.hpp"

#include "prvsly_kit_meters.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly::nextstep {

namespace {

/// How far a lamp's glow reaches past its edge: `2` pixels, as far as WebKit
/// draws a `box-shadow` blurred by one.
constexpr int kGlowReach = 2;

/**
 * @brief How much of each pixel a blurred edge covers, as WebKit blurs a
 *        `box-shadow: 0 0 1px`, read off the mockup's screenshot: from the
 *        second pixel outside the edge to the second inside, out of
 *        `kFullCoverage`. Further out it covers nothing, further in all.
 *
 * WebKit's pixels beside a lit lamp hold its glow's color at 0.325 of the
 * full and a column further out at 0.075; inside, the edge's pixel is
 * covered 0.675 and the next 0.925, the same blur from the other side.
 */
constexpr auto kBlurredEdge = std::to_array<std::uint8_t>({19, 83, 172, 236});
static_assert(kBlurredEdge.size() == static_cast<std::size_t>(kGlowReach) * 2U, "the blur reaches as far in as out");

/**
 * @brief How much of a pixel the blurred edges of a lamp's box cover along
 *        one direction.
 * @param offset The pixel, from the box's first one; negative before it.
 * @param length The box's length along this direction, from `1` up.
 * @return From `0` to `kFullCoverage`: the blurred leading edge's cover less
 *         the trailing one's.
 */
int CoverAlong(int offset, int length) {
  const auto step = [](int from_edge) {
    if (from_edge < -kGlowReach) {
      return 0;
    }
    if (from_edge >= kGlowReach) {
      return static_cast<int>(kFullCoverage);
    }
    const int pixel = from_edge + kGlowReach;
    return static_cast<int>(At(std::span{kBlurredEdge}, static_cast<std::size_t>(pixel)));
  };
  return step(offset) - step(offset - length);
}

/**
 * @brief One channel of the kit's green so far along.
 * @param shift Where the channel starts in a color, `kRedShift`,
 *        `kGreenShift` or `0`.
 * @param along From `0` to `1`.
 * @return The channel, `0` to `kChannelMask`, in its place.
 */
std::uint32_t GreenChannel(unsigned shift, double along) {
  const double start = static_cast<double>((kit::kLampLiveStart >> shift) & kChannelMask);
  const double end = static_cast<double>((kit::kLampLive >> shift) & kChannelMask);
  return static_cast<std::uint32_t>(std::lround(start + ((end - start) * along))) << shift;
}

/**
 * @brief A lit lamp of a color zone.
 * @param core Its own color.
 * @param glow The color it glows in.
 * @return It.
 */
constexpr Lamp LitLamp(std::uint32_t core, std::uint32_t glow) { return {.lit = true, .core = core, .glow = glow}; }

}  // namespace

std::uint32_t GreenAlong(double along) {
  const double held = std::clamp(along, 0.0, 1.0);
  return GreenChannel(kRedShift, held) | GreenChannel(kGreenShift, held) | GreenChannel(0, held);
}

int LitLamps(double share, int count) {
  return static_cast<int>(std::lround(std::clamp(share, 0.0, 1.0) * static_cast<double>(count)));
}

Lamp RowLamp(int place, int count, double share) {
  if (place >= LitLamps(share, count)) {
    return {};
  }
  const double along = static_cast<double>(place) / static_cast<double>(count);
  if (along >= kit::kLedsHotFrom) {
    return LitLamp(kit::kLampHot, kit::kHot);
  }
  if (along >= kit::kLedsWarmFrom) {
    return LitLamp(kit::kLampWarm, kit::kWarm);
  }
  const int green = static_cast<int>(std::ceil(static_cast<double>(count) * kit::kLedsWarmFrom));
  const std::uint32_t core = GreenAlong(static_cast<double>(place) / static_cast<double>(std::max(green - 1, 1)));
  return LitLamp(core, core);
}

double ChartTop(std::span<const std::optional<double>> history, double floor) {
  double highest = 0.0;
  for (const std::optional<double> &value : history) {
    if (value) {
      highest = std::max(highest, *value);
    }
  }
  return std::max(floor, std::ceil(highest));
}

Lamp ChartLamp(int place, int lamps, std::optional<double> value, const ChartScale &scale) {
  const int lit = value && scale.top > 0.0 ? LitLamps(*value / scale.top, lamps) : 0;
  if (place >= lit) {
    return {};
  }
  const double stands = static_cast<double>(place + 1) / static_cast<double>(lamps) * scale.top;
  if (stands > scale.hot) {
    return LitLamp(kit::kLampHot, kit::kHot);
  }
  if (stands > scale.warm) {
    return LitLamp(kit::kLampWarm, kit::kWarm);
  }
  const std::uint32_t core = GreenAlong(stands / scale.warm);
  return LitLamp(core, core);
}

void DrawLampField(Canvas &canvas, const Rect &field) {
  canvas.Fill(field, Color565(kit::kBlack));
  DrawEdge(canvas, field, Edge::Sunken);
}

void DrawLamp(Canvas &canvas, const Rect &box, const Lamp &lamp) {
  if (lamp.lit) {
    const std::uint16_t glow = Color565(lamp.glow);
    for (int down = -kGlowReach; down < box.height + kGlowReach; ++down) {
      for (int across = -kGlowReach; across < box.width + kGlowReach; ++across) {
        const bool inside = down >= 0 && down < box.height && across >= 0 && across < box.width;
        if (inside) {
          continue;
        }
        const int cover = CoverAlong(across, box.width) * CoverAlong(down, box.height) / static_cast<int>(kFullCoverage);
        canvas.Blend({.column = box.left + across, .row = box.top + down}, {.color = glow, .coverage = static_cast<std::uint8_t>(cover)});
      }
    }
  }
  canvas.Fill(box, Color565(lamp.core));
}

}  // namespace prvsly::nextstep
