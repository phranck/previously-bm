/**
 * @file file_sync.cpp
 * @brief The NeXT's writes waiting to be pushed out: see `file_sync.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/next/file_sync.hpp"

namespace prvsly::next {

void FileSync::Written(double now, std::uint32_t bytes) {  // NOLINT(bugprone-easily-swappable-parameters): the time, then the size, as `file_sync.hpp` documents
  if (!m_bPending) {
    m_bPending = true;
    m_fFirstPending = now;
  }
  m_fLastWrite = now;
  ++m_nWrites;
  m_nBytes += bytes;
}

bool FileSync::Due(double now) const {
  return m_bPending && (now - m_fLastWrite >= kQuietSeconds || now - m_fFirstPending >= kBusySeconds);
}

void FileSync::Synced() {
  if (m_bPending) {
    ++m_nSyncs;
  }
  m_bPending = false;
}

}  // namespace prvsly::next
