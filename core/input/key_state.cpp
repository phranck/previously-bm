/**
 * @file key_state.cpp
 * @brief The keyboards' union: see `key_state.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/input/key_state.hpp"

#include <algorithm>

namespace input {

bool KeyState::IsRollover(const KeyReport &report) {
  return std::ranges::find(report.keys, kRolloverError) != report.keys.end();
}

std::array<bool, kUsageCount> KeyState::Union() const {
  std::array<bool, kUsageCount> down{};
  unsigned modifiers = 0;
  for (const KeyReport &report : m_Reports) {
    modifiers |= report.modifiers;
    for (const std::uint8_t usage : report.keys) {
      if (usage >= kFirstKeyUsage) {
        down.at(usage) = true;
      }
    }
  }
  for (unsigned bit = 0; bit < kModifierCount; bit++) {
    down.at(kFirstModifierUsage + bit) = ((modifiers >> bit) & 1U) != 0;
  }
  return down;
}

}  // namespace input
