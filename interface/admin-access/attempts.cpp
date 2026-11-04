/**
 * @file attempts.cpp
 * @brief How often each source got the password wrong: see `attempts.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-access/attempts.hpp"

#include <algorithm>

namespace prvsly::admin {

Attempts::Slot *Attempts::Find(SourceAddress source, double now) {  // NOLINT(bugprone-easily-swappable-parameters): an address and a time
  const auto found = std::ranges::find_if(m_Slots, [source](const Slot &slot) { return slot.used && slot.source == source; });
  if (found == m_Slots.end()) {
    return nullptr;
  }
  if (now - found->window_start >= m_Window) {
    *found = Slot{};
    return nullptr;
  }
  return &*found;
}

bool Attempts::TooMany(SourceAddress source, double now) {
  const Slot *const slot = Find(source, now);
  return slot != nullptr && slot->count >= m_Allowed;
}

void Attempts::Wrong(SourceAddress source, double now) {
  Slot *slot = Find(source, now);
  if (slot == nullptr) {
    const auto unused = std::ranges::find_if(m_Slots, [](const Slot &candidate) { return !candidate.used; });
    slot = unused != m_Slots.end() ? &*unused : &*std::ranges::min_element(m_Slots, {}, &Slot::window_start);
    *slot = {.used = true, .source = source, .count = 0, .window_start = now};
  }
  ++slot->count;
}

void Attempts::Forget(SourceAddress source) {
  const auto found = std::ranges::find_if(m_Slots, [source](const Slot &slot) { return slot.used && slot.source == source; });
  if (found != m_Slots.end()) {
    *found = Slot{};
  }
}

}  // namespace prvsly::admin
