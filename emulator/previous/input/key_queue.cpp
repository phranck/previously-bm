/**
 * @file key_queue.cpp
 * @brief Keys waiting for the NeXT: see `key_queue.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/input/key_queue.hpp"

#include "core/memory/span_at.hpp"

#include <span>

namespace prvsly {

void KeyQueue::Push(input::KeyChange change) {
  if (m_nCount == kCapacity) {
    return;
  }
  At(std::span{m_Keys}, (m_nFirst + m_nCount) % kCapacity) = change;
  ++m_nCount;
}

bool KeyQueue::PushAll(std::span<const input::KeyChange> changes) {
  if (changes.size() > kCapacity - m_nCount) {
    return false;
  }
  for (const input::KeyChange &change : changes) {
    Push(change);
  }
  return true;
}

void KeyQueue::Clear() {
  m_nFirst = 0;
  m_nCount = 0;
}

std::optional<input::KeyChange> KeyQueue::Next(bool adb) {
  if (m_nCount == 0) {
    return std::nullopt;
  }
  if (adb && m_nAdbWait > 0) {
    --m_nAdbWait;
    return std::nullopt;
  }
  m_nAdbWait = kAdbTicks - 1;
  const input::KeyChange change = At(std::span{m_Keys}, m_nFirst);
  m_nFirst = (m_nFirst + 1) % kCapacity;
  --m_nCount;
  return change;
}

}  // namespace prvsly
