/**
 * @file log_sync.hpp
 * @brief When the log file is synced to the card: while pieces are written, every `log_sync::kWhileWriting`; with nothing queued, `log_sync::kWhenIdle` after the last sync, and only once the file was written since.
 *
 * The Pi's log device (`boards/raspberry-pi/log/log_device.hpp`) asks this
 * on core 3, where it writes and syncs, and on core 0, where
 * `LogDevice::HasWork()` decides whether to wake core 3. Both ask the same
 * rule, so core 0 wakes core 3 only for a sync that is due, and core 3
 * never spins on one that is not.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_LOG_LOG_SYNC_HPP_
#define PRVSLY_CORE_LOG_LOG_SYNC_HPP_

#include <chrono>

namespace prvsly::log_sync {

/**
 * @brief How old the last sync is when a write syncs again while pieces keep coming: 3 s.
 *
 * The Pi can be switched off at any time, so a log written without a pause
 * is synced this often. A shorter time loses less of the log at a power cut
 * and writes the card more often.
 */
inline constexpr std::chrono::seconds kWhileWriting{3};

/**
 * @brief How old the last sync is when a file written since is synced with nothing queued: 500 ms.
 *
 * The log that stops coming is on the card this soon after its last line.
 */
inline constexpr std::chrono::milliseconds kWhenIdle{500};

/**
 * @brief Whether a write syncs the file after its piece.
 * @tparam Rep The duration's count type.
 * @tparam Period The duration's tick length.
 * @param since_sync How long ago the last sync was.
 * @return `true` once `since_sync` reaches `kWhileWriting`; `false` before.
 */
template <class Rep, class Period>
[[nodiscard]] constexpr bool DueWhileWriting(std::chrono::duration<Rep, Period> since_sync) {
  return since_sync >= kWhileWriting;
}

/**
 * @brief Whether the file is synced with nothing queued.
 * @tparam Rep The duration's count type.
 * @tparam Period The duration's tick length.
 * @param unsynced Whether the file was written since its last sync.
 * @param since_sync How long ago the last sync was.
 * @return `true` if `unsynced` and `since_sync` reaches `kWhenIdle`; `false` otherwise, always for a file synced already.
 */
template <class Rep, class Period>
[[nodiscard]] constexpr bool DueWhenIdle(bool unsynced, std::chrono::duration<Rep, Period> since_sync) {
  return unsynced && since_sync >= kWhenIdle;
}

}  // namespace prvsly::log_sync

#endif  // PRVSLY_CORE_LOG_LOG_SYNC_HPP_
