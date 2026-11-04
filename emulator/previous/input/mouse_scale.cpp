/**
 * @file mouse_scale.cpp
 * @brief A mouse's moves scaled: see `mouse_scale.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/input/mouse_scale.hpp"

#include <algorithm>
#include <cmath>

namespace prvsly {

namespace {

/// The exponent that leaves a move's size out of the scale: `1.0`. With any
/// other `MouseScaling::exponent`, `MouseScale::Scale()` multiplies a move by
/// its size to that power less one.
constexpr float kNoExponent = 1.0F;
/// The most counts a scaled move gives in either direction: `32767`, far
/// beyond any mouse's move in a tick, and well inside an `int` (SEI CERT
/// FLP34-C). A larger scaled move is cut to it, and what it lost is not
/// kept.
constexpr float kLargestMove = 32767.0F;

}  // namespace

MouseMove MouseScale::Scale(MouseMove move, MouseScaling scaling) {
  auto x = static_cast<float>(move.dx);
  auto y = static_cast<float>(move.dy);
  float factor = scaling.linear;
  const float size = std::fabs(x) + std::fabs(y);
  if (scaling.exponent != kNoExponent && size > 0.0F) {
    factor *= std::pow(size, scaling.exponent) / size;
  }
  x = std::clamp((x * factor) + m_fLeftX, -kLargestMove, kLargestMove);
  y = std::clamp((y * factor) + m_fLeftY, -kLargestMove, kLargestMove);
  const MouseMove scaled{.dx = static_cast<int>(x), .dy = static_cast<int>(y)};
  m_fLeftX = x - static_cast<float>(scaled.dx);
  m_fLeftY = y - static_cast<float>(scaled.dy);
  return scaled;
}

}  // namespace prvsly
