/**
 * @file disk_tally.cpp
 * @brief The NeXT's disk work added up: see `disk_tally.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/disk_tally.hpp"

namespace prvsly::machine {

namespace {

/// Microseconds in a second: `1000000.0`. `host_get_counter()` turns the
/// machine's time into microseconds by the same factor and rounding
/// (`kMicrosecondsPerSecond` in `emulator/previous/host/host_calls.cpp`),
/// which the machine module may not include, since the host module comes
/// below it.
constexpr double kMicrosecondsPerSecond = 1000000.0;

}  // namespace

std::uint64_t MicrosecondsOf(double seconds) {
  return seconds > 0.0 ? static_cast<std::uint64_t>(seconds * kMicrosecondsPerSecond) : 0;
}

void DiskTally::FileBegins(FileAccess access, std::uint32_t bytes, double now) {
  m_Access = access;
  m_Bytes = bytes;
  m_Began = now;
}

double DiskTally::FileEnds(double now) {
  const double seconds = now > m_Began ? now - m_Began : 0.0;
  if (m_Access == FileAccess::Read) {
    ++m_Reads;
    m_ReadBytes += m_Bytes;
    m_ReadSeconds += seconds;
  } else {
    ++m_Writes;
    m_WriteBytes += m_Bytes;
    m_WriteSeconds += seconds;
  }
  return seconds;
}

void DiskTally::ScsiTimeModeled(std::int64_t microseconds) {
  ++m_ScsiTransfers;
  m_ScsiMicroseconds += microseconds > 0 ? static_cast<std::uint64_t>(microseconds) : 0;
}

DiskTotals DiskTally::Totals() const {
  return {.file_reads = m_Reads,
          .file_read_bytes = m_ReadBytes,
          .file_read_microseconds = MicrosecondsOf(m_ReadSeconds),
          .file_writes = m_Writes,
          .file_write_bytes = m_WriteBytes,
          .file_write_microseconds = MicrosecondsOf(m_WriteSeconds),
          .scsi_transfers = m_ScsiTransfers,
          .scsi_modeled_microseconds = m_ScsiMicroseconds};
}

}  // namespace prvsly::machine
