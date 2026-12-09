/**
 * @file disk_write_buffer.cpp
 * @brief A disk's bytes handed to the card in large writes: see `disk_write_buffer.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-setup/disk_write_buffer.hpp"

#include <algorithm>

namespace prvsly::admin {

bool DiskWriteBuffer::Begin() {
  m_nHeld = 0;
  return m_Buffer.Allocate(kDiskWriteBytes);
}

void DiskWriteBuffer::End() {
  m_Buffer.Reset();
  m_nHeld = 0;
}

bool DiskWriteBuffer::Add(std::span<const std::uint8_t> bytes, DiskWriter &writer) {
  const std::span<std::uint8_t> buffer = m_Buffer.Span();
  if (buffer.empty()) {
    return bytes.empty();
  }
  while (!bytes.empty()) {
    const std::size_t count = std::min(bytes.size(), buffer.size() - m_nHeld);
    std::ranges::copy(bytes.first(count), buffer.subspan(m_nHeld).begin());
    m_nHeld += count;
    bytes = bytes.subspan(count);
    if (m_nHeld == buffer.size() && !Flush(writer)) {
      return false;
    }
  }
  return true;
}

bool DiskWriteBuffer::Flush(DiskWriter &writer) {
  if (m_nHeld == 0) {
    return true;
  }
  const std::size_t held = m_nHeld;
  m_nHeld = 0;
  return writer.Write(m_Buffer.Span().first(held));
}

}  // namespace prvsly::admin
