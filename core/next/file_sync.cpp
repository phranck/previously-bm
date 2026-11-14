/**
 * @file file_sync.cpp
 * @brief The NeXT's writes waiting to be pushed out: see `file_sync.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/next/file_sync.hpp"

#include <cerrno>

namespace prvsly::next {

namespace {

/// The first descriptor that can be a file, after the standard three: `3`.
constexpr int kFirstFile = 3;
/// The descriptors written out end before it: `30`, so `3` to `29` are synced.
/// The Pi's C library has 20 open files, so every possible file is covered.
constexpr int kFilesWrittenOut = 30;

}  // namespace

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

bool SynchronizeFiles(FileSync &sync, Flush flush, Sync sync_call) {
  if (flush(nullptr) != 0) {
    return false;
  }
  bool failed = false;
  for (int descriptor = kFirstFile; descriptor < kFilesWrittenOut; ++descriptor) {
    if (sync_call(descriptor) != 0 && errno != EBADF) {
      // Keep syncing the other files, but never clear the pending write.
      failed = true;
    }
  }
  if (failed) {
    return false;
  }
  sync.Synced();
  return true;
}

}  // namespace prvsly::next
