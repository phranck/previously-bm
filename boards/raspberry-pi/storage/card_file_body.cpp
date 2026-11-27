/**
 * @file card_file_body.cpp
 * @brief A file on the card as the body of an answer: see `card_file_body.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/storage/card_file_body.hpp"

#include <algorithm>
#include <cstring>

namespace prvsly {

bool CardFileBody::Open(std::string_view path) {
  m_nSize = 0;
  m_nPosition = 0;
  m_Path.fill('\0');
  if (path.size() >= m_Path.size() || m_File.Open(path, card::Mode::Read) != card::Result::Ok) {
    return false;
  }
  std::memcpy(m_Path.data(), path.data(), path.size());
  m_nSize = m_File.Size();
  return true;
}

bool CardFileBody::MoveTo(std::size_t offset) const {
  if (!m_File.IsOpen() && m_File.Open(m_Path.data(), card::Mode::Read) != card::Result::Ok) {
    return false;
  }
  if (m_File.Seek(offset) != card::Result::Ok) {
    return false;
  }
  m_nPosition = offset;
  return true;
}

std::size_t CardFileBody::Read(std::size_t offset, std::span<char> out) const {
  if (offset > m_nSize || m_Path.front() == '\0') {
    return 0;
  }
  const std::size_t wanted = std::min(out.size(), m_nSize - offset);
  if (wanted == 0) {
    return 0;
  }
  if ((offset != m_nPosition || !m_File.IsOpen()) && !MoveTo(offset)) {
    return 0;
  }
  std::size_t read = 0;
  if (m_File.Read(out.first(wanted), read) != card::Result::Ok) {
    return 0;
  }
  m_nPosition += read;
  return read;
}

void CardFileBody::Release() const {
  if (m_File.IsOpen()) {
    // The response is already complete or aborted. A close failure changes
    // neither its result nor the clean state needed by the next lease.
    static_cast<void>(m_File.Close());
  }
  m_Path.fill('\0');
  m_nSize = 0;
  m_nPosition = 0;
}

}  // namespace prvsly
