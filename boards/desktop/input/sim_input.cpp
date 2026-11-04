/**
 * @file sim_input.cpp
 * @brief The desktop simulator's keyboard and mouse: see `sim_input.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/desktop/input/sim_input.hpp"

namespace prvsly::desktop {

std::optional<input::KeyChange> SimInput::Next() {
  std::optional<input::KeyChange> change = m_Keys.Pop();
  if (change) {
    m_Held.Apply(*change);
  }
  return change;
}

void SimInput::Move(const input::MouseMotion &motion) {
  m_Mouse.dx += motion.dx;
  m_Mouse.dy += motion.dy;
  m_Mouse.buttons = motion.buttons & input::kMouseButtons;
  m_bMouseUsed = true;
}

std::optional<input::MouseMotion> SimInput::TakeMouse() {
  if (!m_bMouseUsed) {
    return std::nullopt;
  }
  const input::MouseMotion motion = m_Mouse;
  m_Mouse.dx = 0;
  m_Mouse.dy = 0;
  return motion;
}

}  // namespace prvsly::desktop
