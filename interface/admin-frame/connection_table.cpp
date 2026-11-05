/**
 * @file connection_table.cpp
 * @brief The table of connections: see `connection_table.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-frame/connection_table.hpp"

#include <optional>

namespace prvsly::admin {

Admission ConnectionTable::Admit(SourceAddress source) {
  if (HeldBy(source) >= kConnectionsPerSource) {
    return Replace(IdlestSlot(source), source);
  }
  for (std::size_t index = 0; index < m_Slots.size(); ++index) {
    if (!m_Slots.at(index).used) {
      m_Slots.at(index) = Arrived(source);
      return {.kind = AdmissionKind::kAdmitted, .slot = index};
    }
  }
  return Replace(IdlestSlot(std::nullopt), source);
}

std::optional<std::size_t> ConnectionTable::IdlestSlot(std::optional<SourceAddress> source) const {
  std::optional<std::size_t> idlest;
  for (std::size_t index = 0; index < m_Slots.size(); ++index) {
    const Slot &slot = m_Slots.at(index);
    const bool eligible = slot.used && slot.idle && (!source || slot.source == *source);
    if (eligible && (!idlest || slot.idle_since < m_Slots.at(*idlest).idle_since)) {
      idlest = index;
    }
  }
  return idlest;
}

Admission ConnectionTable::Replace(std::optional<std::size_t> slot, SourceAddress source) {
  if (!slot) {
    return {};
  }
  m_Slots.at(*slot) = Arrived(source);
  return {.kind = AdmissionKind::kReplaced, .slot = *slot};
}

ConnectionTable::Slot ConnectionTable::Arrived(SourceAddress source) { return {.used = true, .idle = false, .source = source, .idle_since = 0.0}; }

void ConnectionTable::Release(std::size_t slot) { m_Slots.at(slot) = Slot{}; }

void ConnectionTable::SetIdle(std::size_t slot, bool idle, double now) {
  Slot &held = m_Slots.at(slot);
  if (idle && !held.idle) {
    held.idle_since = now;
  }
  held.idle = idle;
}

unsigned ConnectionTable::HeldBy(SourceAddress source) const {
  unsigned held = 0;
  for (const Slot &slot : m_Slots) {
    held += slot.used && slot.source == source ? 1U : 0U;
  }
  return held;
}

}  // namespace prvsly::admin
