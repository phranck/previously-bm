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

bool CardFileBody::MoveTo(std::size_t offset, std::span<char> scratch) const {
  if (m_File.Open(m_Path.data(), card::Mode::Read) != card::Result::Ok) {
    return false;
  }
  m_nPosition = 0;
  while (m_nPosition < offset) {
    std::size_t read = 0;
    const std::size_t wanted = std::min(scratch.size(), offset - m_nPosition);
    if (wanted == 0 || m_File.Read(scratch.first(wanted), read) != card::Result::Ok || read == 0) {
      return false;
    }
    m_nPosition += read;
  }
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
  if ((offset != m_nPosition || !m_File.IsOpen()) && !MoveTo(offset, out)) {
    return 0;
  }
  std::size_t read = 0;
  if (m_File.Read(out.first(wanted), read) != card::Result::Ok) {
    return 0;
  }
  m_nPosition += read;
  return read;
}

}  // namespace prvsly
