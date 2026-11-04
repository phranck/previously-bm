/**
 * @file byte_ring.cpp
 * @brief A ring of bytes: see `byte_ring.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/sockets/byte_ring.hpp"

#include <algorithm>

namespace prvsly {

std::size_t ByteRing::Put(std::span<const std::uint8_t> bytes) {
  if (m_Bytes.Empty() && !m_Bytes.Allocate(kCapacity)) {
    return 0;
  }
  const std::span<std::uint8_t> ring = m_Bytes.Span();
  std::size_t taken = 0;
  while (taken < bytes.size() && m_nSize < kCapacity) {
    const std::size_t end = (m_nFirst + m_nSize) % kCapacity;
    const std::size_t count = std::min({kCapacity - end, kCapacity - m_nSize, bytes.size() - taken});
    std::ranges::copy(bytes.subspan(taken, count), ring.subspan(end, count).begin());
    m_nSize += count;
    taken += count;
  }
  return taken;
}

std::size_t ByteRing::Take(std::span<std::uint8_t> bytes) {
  const std::span<const std::uint8_t> ring = m_Bytes.Span();
  std::size_t given = 0;
  while (given < bytes.size() && m_nSize > 0) {
    const std::size_t count = std::min({kCapacity - m_nFirst, m_nSize, bytes.size() - given});
    std::ranges::copy(ring.subspan(m_nFirst, count), bytes.subspan(given, count).begin());
    m_nFirst = (m_nFirst + count) % kCapacity;
    m_nSize -= count;
    given += count;
  }
  return given;
}

void ByteRing::Clear() {
  m_Bytes.Reset();
  m_nFirst = 0;
  m_nSize = 0;
}

}  // namespace prvsly
