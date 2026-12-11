/**
 * @file menu_pointer.cpp
 * @brief The Control Board's pointer: see `menu_pointer.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/menu_pointer.hpp"

#include "core/memory/span_at.hpp"

#include "prvsly_kit_tokens.hpp"

#include <algorithm>
#include <string_view>

namespace prvsly::f12 {

namespace {

/// A pixel of the arrow that is black.
constexpr char kInk = '#';
/// One that is yellow, its edge.
constexpr char kEdge = 'o';
/// The arrow, a row a line: `kInk` black, `kEdge` yellow, anything else
/// leaves the picture as it is.
constexpr std::array<std::string_view, kArrowHeight> kArrow{
    "oo.........",
    "o#o........",
    "o##o.......",
    "o###o......",
    "o####o.....",
    "o#####o....",
    "o######o...",
    "o#######o..",
    "o########o.",
    "o#####ooooo",
    "o##o##o....",
    "o#o.o##o...",
    "oo..o##o...",
    "o....o##o..",
    ".....o##o..",
    "......oo...",
};
/// Where a click counts in the arrow: its first black pixel, `1` in and
/// `1` down from its top left.
constexpr nextstep::Point kHotSpot{.column = 1, .row = 1};
/// What a side is divided by for its middle: `2`.
constexpr int kHalves = 2;

}  // namespace

std::size_t Pointer::PixelIndex(int column, int row) const {
  return (static_cast<std::size_t>(row) * static_cast<std::size_t>(m_Area.width)) + static_cast<std::size_t>(column);
}

bool Pointer::InPicture(int column, int row) const { return column >= 0 && column < m_Area.width && row >= 0 && row < m_Area.height; }

void Pointer::SetArea(MenuSize area) {
  if (area.width == m_Area.width && area.height == m_Area.height) {
    return;
  }
  m_Area = area;
  m_Tip = {.column = area.width / kHalves, .row = area.height / kHalves};
  m_bDrawn = false;
}

ButtonStep LeftButton::Take(bool down, bool moved) {
  const bool was = m_bDown;
  m_bDown = down;
  if (down && !was) {
    return ButtonStep::Pressed;
  }
  if (!down && was) {
    return ButtonStep::Released;
  }
  return down && moved ? ButtonStep::Dragged : ButtonStep::None;
}

void Pointer::MoveTo(nextstep::Point tip) {
  m_Tip = {.column = std::clamp(tip.column, 0, m_Area.width - 1), .row = std::clamp(tip.row, 0, m_Area.height - 1)};
}

void Pointer::MoveBy(int right, int down) { MoveTo({.column = m_Tip.column + right, .row = m_Tip.row + down}); }

void Pointer::Draw(std::span<std::uint16_t> picture) {
  m_Drawn = {.column = m_Tip.column - kHotSpot.column, .row = m_Tip.row - kHotSpot.row};
  const std::uint16_t ink = nextstep::Color565(kit::kBlack);
  const std::uint16_t edge = nextstep::Color565(kPointerEdgeRgb);
  for (int down = 0; down < kArrowHeight; ++down) {
    const std::string_view line = At(std::span{kArrow}, static_cast<std::size_t>(down));
    for (int across = 0; across < kArrowWidth; ++across) {
      const int column = m_Drawn.column + across;
      const int row = m_Drawn.row + down;
      if (!InPicture(column, row)) {
        continue;
      }
      std::uint16_t &pixel = At(picture, PixelIndex(column, row));
      At(std::span{m_Under}, (static_cast<std::size_t>(down) * kArrowWidth) + static_cast<std::size_t>(across)) = pixel;
      const char kind = At(std::span<const char>{line}, static_cast<std::size_t>(across));
      if (kind == kInk || kind == kEdge) {
        pixel = kind == kInk ? ink : edge;
      }
    }
  }
  m_bDrawn = true;
}

void Pointer::Erase(std::span<std::uint16_t> picture) {
  if (!m_bDrawn) {
    return;
  }
  for (int down = 0; down < kArrowHeight; ++down) {
    for (int across = 0; across < kArrowWidth; ++across) {
      const int column = m_Drawn.column + across;
      const int row = m_Drawn.row + down;
      if (InPicture(column, row)) {
        At(picture, PixelIndex(column, row)) =
            At(std::span{m_Under}, (static_cast<std::size_t>(down) * kArrowWidth) + static_cast<std::size_t>(across));
      }
    }
  }
  m_bDrawn = false;
}

}  // namespace prvsly::f12
