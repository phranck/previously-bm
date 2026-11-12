/**
 * @file stream_count.cpp
 * @brief The stream table: see `stream_count.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-frame/stream_count.hpp"

#include <algorithm>

namespace prvsly::admin {

bool StreamCount::Take(SourceAddress source) {
  const auto held = static_cast<std::size_t>(std::ranges::count_if(m_Slots, [source](const Slot &slot) { return slot.used && slot.source == source; }));
  const auto open = static_cast<std::size_t>(std::ranges::count_if(m_Slots, [](const Slot &slot) { return slot.used; }));
  const auto free_slot = std::ranges::find_if(m_Slots, [](const Slot &slot) { return !slot.used; });
  if (held >= m_Limits.per_source || open >= m_Limits.in_all || free_slot == m_Slots.end()) {
    return false;
  }
  *free_slot = Slot{.used = true, .source = source};
  return true;
}

void StreamCount::GiveBack(SourceAddress source) {
  const auto owned = std::ranges::find_if(m_Slots, [source](const Slot &slot) { return slot.used && slot.source == source; });
  if (owned != m_Slots.end()) {
    *owned = Slot{};
  }
}

}  // namespace prvsly::admin
