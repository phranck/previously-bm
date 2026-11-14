/**
 * @file file_sync.hpp
 * @brief When the NeXT's files are pushed out to the card.
 *
 * Previous writes the NeXT's disks straight to their images on the card, and
 * the Pi can lose its power at any time. Pushing a file out writes the
 * sector FatFs holds for it and its directory entry (`f_sync()` in Circle's
 * `addon/fatfs/ff.c`), so up to two sectors of the card for each file that was
 * written since the last time. The files are pushed out once the NeXT has
 * stopped writing for `kQuietSeconds`, and at the latest `kBusySeconds` after
 * the first write that waits while it keeps writing. Before the Pi restarts
 * or switches off, and when the NeXT stops, they are pushed out at once
 * (`emulator/previous/machine/front_end.cpp`).
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_NEXT_FILE_SYNC_HPP_
#define PRVSLY_CORE_NEXT_FILE_SYNC_HPP_

#include <cstdint>
#include <cstdio>
#include <unistd.h>

namespace prvsly::next {

/** @brief The NeXT's writes waiting to be pushed out, and what was written so far. */
class FileSync {
public:
  /// How long the NeXT has to stop writing before its files are pushed out,
  /// in seconds: `2.0`. NeXTSTEP writes in bursts, and a burst is then pushed
  /// out once, after it.
  static constexpr double kQuietSeconds = 2.0;
  /// The longest a write waits while the NeXT keeps writing, in seconds:
  /// `5.0`, so a power loss costs at most this much of what the NeXT wrote.
  static constexpr double kBusySeconds = 5.0;

  /**
   * @brief Notes that the NeXT wrote to one of its files.
   * @param now The time, in seconds, on a clock that only goes forward.
   * @param bytes What it wrote, in bytes; any.
   */
  void Written(double now, std::uint32_t bytes);

  /**
   * @brief Whether the files are to be pushed out now.
   * @param now The time, as `Written()` takes it.
   * @return `true` if a write waits and either the NeXT wrote nothing for
   *         `kQuietSeconds` or the first write that waits is `kBusySeconds`
   *         old; `false` otherwise, and without a write waiting.
   */
  [[nodiscard]] bool Due(double now) const;

  /** @brief Notes that the files were pushed out. A write that waited is
   *         counted as a sync; none waiting changes nothing. */
  void Synced();

  /**
   * @brief The writes noted so far.
   * @return Their number; `0` at the start.
   */
  [[nodiscard]] std::uint64_t Writes() const { return m_nWrites; }

  /**
   * @brief The bytes written so far.
   * @return Their number; `0` at the start.
   */
  [[nodiscard]] std::uint64_t Bytes() const { return m_nBytes; }

  /**
   * @brief The syncs that had a write waiting so far.
   * @return Their number; `0` at the start.
   */
  [[nodiscard]] std::uint64_t Syncs() const { return m_nSyncs; }

private:
  bool m_bPending = false;           ///< Whether a write waits; `false` at the start.
  double m_fFirstPending = 0.0;      ///< When the first write that waits was, in seconds; `0` at the start.
  double m_fLastWrite = 0.0;         ///< When the last write was, in seconds; `0` at the start.
  std::uint64_t m_nWrites = 0;       ///< The writes noted; `0` at the start.
  std::uint64_t m_nBytes = 0;        ///< The bytes written; `0` at the start.
  std::uint64_t m_nSyncs = 0;        ///< The syncs that had a write waiting; `0` at the start.
};

/// A C-stream flush operation, `std::fflush` in production.
using Flush = int (*)(FILE *);
/// A descriptor sync operation, `::fsync` in production.
using Sync = int (*)(int);

/**
 * @brief Flushes the C streams and syncs every possible NeXT file descriptor.
 *
 * Descriptors `3` through `29` are checked. `EBADF` means no open file and is
 * not a card failure. Every other sync error leaves the write pending, while
 * the remaining descriptors are still synced. `FileSync::Synced()` runs only
 * after the flush and every required sync succeed.
 *
 * @param sync The pending-write state.
 * @param flush The flush operation, or the test's probe.
 * @param sync_call The sync operation, or the test's probe.
 * @return `true` after complete success, `false` with the pending state kept.
 */
[[nodiscard]] bool SynchronizeFiles(FileSync &sync, Flush flush = std::fflush, Sync sync_call = ::fsync);

}  // namespace prvsly::next

#endif  // PRVSLY_CORE_NEXT_FILE_SYNC_HPP_
