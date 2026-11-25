/**
 * @file canvas.cpp
 * @brief An RGB565 picture the menu is drawn into: see `canvas.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/nextstep/canvas.hpp"

#include "core/memory/span_at.hpp"

#include <algorithm>
#include <cstddef>

namespace prvsly::nextstep {

namespace {

/**
 * @brief Whether a shape fits a buffer and has something to draw into.
 * @param pixels The buffer's pixels.
 * @param shape The shape.
 * @return `true` if both sides are `1` or more, the pitch is at least the
 *         width, and the buffer holds `pitch` pixels for each row but the
 *         last and `width` for the last.
 */
bool Fits(std::span<const std::uint16_t> pixels, CanvasShape shape) {
  if (shape.width <= 0 || shape.height <= 0 || shape.pitch < shape.width) {
    return false;
  }
  const std::size_t rows_before_last = static_cast<std::size_t>(shape.height) - 1;
  return pixels.size() >= static_cast<std::size_t>(shape.width) &&
         (pixels.size() - static_cast<std::size_t>(shape.width)) / static_cast<std::size_t>(shape.pitch) >= rows_before_last;
}

/**
 * @brief The part two rectangles share.
 * @param one A rectangle.
 * @param other Another, any.
 * @return Their overlap, empty where they don't overlap. Long arithmetic, so
 *         a rectangle near the int's ends doesn't wrap.
 */
Rect Overlap(const Rect &one, const Rect &other) {
  const int left = std::max(one.left, other.left);
  const int top = std::max(one.top, other.top);
  const long long right = std::min(static_cast<long long>(one.left) + one.width, static_cast<long long>(other.left) + other.width);
  const long long bottom = std::min(static_cast<long long>(one.top) + one.height, static_cast<long long>(other.top) + other.height);
  return {.left = left,
          .top = top,
          .width = static_cast<int>(std::max(0LL, right - left)),
          .height = static_cast<int>(std::max(0LL, bottom - top))};
}

}  // namespace

Canvas::Canvas(std::span<std::uint16_t> pixels, CanvasShape shape)
    : m_Pixels(Fits(pixels, shape) ? pixels : std::span<std::uint16_t>{}),
      m_Shape(Fits(pixels, shape) ? shape : CanvasShape{}),
      m_Clip{.width = m_Shape.width, .height = m_Shape.height} {}

bool Canvas::Inside(Point point) const {
  return point.column >= m_Clip.left && point.row >= m_Clip.top && point.column - m_Clip.left < m_Clip.width &&
         point.row - m_Clip.top < m_Clip.height;
}

void Canvas::Set(Point point, std::uint16_t color) {
  if (!Inside(point)) {
    return;
  }
  At(m_Pixels, (static_cast<std::size_t>(point.row) * static_cast<std::size_t>(m_Shape.pitch)) +
                   static_cast<std::size_t>(point.column)) = color;
}

void Canvas::Blend(Point point, Ink ink) {
  const std::uint16_t color = ink.color;
  const std::uint8_t coverage = ink.coverage;
  if (coverage == 0 || !Inside(point)) {
    return;
  }
  std::uint16_t &pixel = At(m_Pixels, (static_cast<std::size_t>(point.row) * static_cast<std::size_t>(m_Shape.pitch)) +
                                          static_cast<std::size_t>(point.column));
  if (coverage == kFullCoverage) {
    pixel = color;
    return;
  }
  const std::uint32_t above = av::Rgb565ToArgb(color);
  const std::uint32_t below = av::Rgb565ToArgb(pixel);
  // Each channel mixed in the coverage's share, rounded to the nearest.
  const auto mix = [above, below, coverage](unsigned shift) {
    const std::uint32_t top = (above >> shift) & kChannelMask;
    const std::uint32_t bottom = (below >> shift) & kChannelMask;
    return static_cast<std::uint8_t>(((top * coverage) + (bottom * (kFullCoverage - coverage)) + (kFullCoverage / 2)) /
                                     kFullCoverage);
  };
  pixel = av::Rgb565FromRgb(mix(kRedShift), mix(kGreenShift), mix(0));
}

void Canvas::Fill(const Rect &rect, std::uint16_t color) {
  const Rect inside = Overlap(rect, m_Clip);
  for (int row = inside.top; row < inside.top + inside.height; ++row) {
    const std::size_t start = (static_cast<std::size_t>(row) * static_cast<std::size_t>(m_Shape.pitch)) +
                              static_cast<std::size_t>(inside.left);
    std::ranges::fill(m_Pixels.subspan(start, static_cast<std::size_t>(inside.width)), color);
  }
}

Canvas Canvas::Clipped(const Rect &clip) const {
  Canvas narrower = *this;
  narrower.m_Clip = Overlap(m_Clip, clip);
  return narrower;
}

Canvas Canvas::Shifted(Point corner) const {
  if (corner.column < 0 || corner.row < 0 || corner.column >= m_Shape.width || corner.row >= m_Shape.height) {
    return {{}, {}};
  }
  const std::size_t first = (static_cast<std::size_t>(corner.row) * static_cast<std::size_t>(m_Shape.pitch)) +
                            static_cast<std::size_t>(corner.column);
  Canvas moved{m_Pixels.subspan(first),
               {.width = m_Shape.width - corner.column, .height = m_Shape.height - corner.row, .pitch = m_Shape.pitch}};
  moved.m_Clip = Overlap(moved.m_Clip, {.left = m_Clip.left - corner.column,
                                        .top = m_Clip.top - corner.row,
                                        .width = m_Clip.width,
                                        .height = m_Clip.height});
  return moved;
}

}  // namespace prvsly::nextstep
