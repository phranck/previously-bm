/**
 * @file sessions.cpp
 * @brief Which browsers are signed in: see `sessions.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-access/sessions.hpp"

#include "core/text/hex_text.hpp"
#include "interface/admin-crypto/same_bytes.hpp"

#include <algorithm>

namespace prvsly::admin {

Sessions::Slot *Sessions::Find(std::string_view identifier) {
  std::array<std::uint8_t, kSessionBytes> bytes{};
  if (!ReadHex(identifier, bytes)) {
    return nullptr;
  }
  Slot *found = nullptr;
  for (Slot &slot : m_Slots) {
    const bool same = crypto::SameBytes(slot.id, bytes);
    if (same && slot.used) {
      found = &slot;
    }
  }
  return found;
}

Sessions::Slot &Sessions::RoomAt(double now) {
  const auto unused = std::ranges::find_if(m_Slots, [](const Slot &slot) { return !slot.used; });
  if (unused != m_Slots.end()) {
    return *unused;
  }
  const auto expired = std::ranges::find_if(m_Slots, [now](const Slot &slot) { return slot.expires_at <= now; });
  if (expired != m_Slots.end()) {
    return *expired;
  }
  return *std::ranges::min_element(m_Slots, {}, &Slot::last_used);
}

SessionId Sessions::Open(std::span<const std::uint8_t, kSessionBytes> random, double now) {
  Slot &slot = RoomAt(now);
  slot.used = true;
  std::copy(random.begin(), random.end(), slot.id.begin());
  slot.expires_at = now + m_Lasting;
  slot.last_used = now;
  SessionId identifier{};
  static_cast<void>(WriteHex(random, identifier));  // the identifier has exactly the size WriteHex asks for
  return identifier;
}

bool Sessions::Holds(std::string_view identifier, double now) {
  Slot *const slot = Find(identifier);
  if (slot == nullptr) {
    return false;
  }
  if (slot->expires_at <= now) {
    *slot = Slot{};
    return false;
  }
  slot->last_used = now;
  return true;
}

void Sessions::Forget(std::string_view identifier) {
  if (Slot *const slot = Find(identifier); slot != nullptr) {
    *slot = Slot{};
  }
}

void Sessions::ForgetThemAll() { m_Slots.fill(Slot{}); }

KeptSessions Sessions::Kept() const {
  KeptSessions kept{};
  std::ranges::transform(m_Slots, kept.begin(), [](const Slot &slot) { return KeptSession{.used = slot.used, .id = slot.id, .expires_at = slot.expires_at}; });
  return kept;
}

void Sessions::Restore(const KeptSessions &kept, double now) {
  for (const KeptSession &session : kept) {
    if (!session.used || session.expires_at <= now) {
      continue;
    }
    Slot &slot = RoomAt(now);
    slot = Slot{.used = true, .id = session.id, .expires_at = std::min(session.expires_at, now + m_Lasting), .last_used = now};
  }
}

}  // namespace prvsly::admin
