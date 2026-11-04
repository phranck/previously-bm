/**
 * @file log_rotation.cpp
 * @brief The log file, kept within its limit: see `log_rotation.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/log/log_rotation.hpp"

namespace prvsly {

bool LogRotation::Open() {
  const std::optional<std::uint32_t> size = m_pFiles->OpenToAppend();
  if (!size) {
    return false;
  }
  m_Size = *size;
  return m_Size < m_Limit || Rotate();
}

bool LogRotation::Write(std::span<const char> text) {
  if (m_Size != 0 && m_Size + text.size() > m_Limit && !Rotate()) {
    return false;
  }
  if (!m_pFiles->Append(text)) {
    return false;
  }
  m_Size += static_cast<std::uint32_t>(text.size());
  return true;
}

bool LogRotation::Rotate() {
  // An older file that cannot be kept costs what the log file held, as a log file started anew always did; the log goes on either way.
  static_cast<void>(m_pFiles->KeepAsOlder());
  m_Size = 0;
  return m_pFiles->StartAnew();
}

}  // namespace prvsly
