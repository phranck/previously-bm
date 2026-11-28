/**
 * @file log_rotation.cpp
 * @brief The log file, kept within its limit: see `log_rotation.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/log/log_rotation.hpp"

#include <algorithm>

namespace prvsly {

bool LogRotation::Open() {
  const std::optional<std::uint32_t> size = m_pFiles->OpenToAppend();
  if (!size) {
    return false;
  }
  m_Size = *size;
  m_RotateAt = m_Limit;
  return m_Size < m_Limit || Rotate(0);
}

bool LogRotation::Write(std::span<const char> text) {
  if (m_Size != 0 && std::uint64_t{m_Size} + text.size() > m_RotateAt && !Rotate(text.size())) {
    return false;
  }
  if (!m_pFiles->Append(text)) {
    return false;
  }
  m_Size += static_cast<std::uint32_t>(text.size());
  return true;
}

bool LogRotation::Rotate(std::size_t incoming) {
  if (m_pFiles->KeepAsOlder()) {
    return StartAnew();
  }
  // The card refuses while the log file or the older file is open elsewhere, such as for a download, so the log file
  // grows on and the card is asked again once it has grown by a step.
  const std::uint64_t most = std::uint64_t{m_Limit} * kMostLimitsWhileRefused;
  const std::optional<std::uint32_t> size = m_pFiles->OpenToAppend();
  if (!size || std::uint64_t{*size} + incoming > most) {
    return StartAnew();
  }
  m_Size = *size;
  m_RotateAt = static_cast<std::uint32_t>(std::min<std::uint64_t>(std::uint64_t{m_Size} + (m_Limit / kRetriesPerLimit), most));
  return true;
}

bool LogRotation::StartAnew() {
  m_Size = 0;
  m_RotateAt = m_Limit;
  return m_pFiles->StartAnew();
}

}  // namespace prvsly
