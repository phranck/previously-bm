/**
 * @file clock_pauses.hpp
 * @brief How long the clock's task waits after an attempt to set the time
 *        from NTP.
 *
 * Right after the network comes up, the first DNS or NTP request sometimes
 * gets no answer (#531). While the clock has never been set, a failed attempt is
 * therefore tried again within seconds, with a pause that grows up to
 * `kRetrySeconds`, so the clock is set soon after the start. Once it has
 * been set, its time is only refreshed, and a failure waits `kRetrySeconds`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_NETWORK_CLOCK_PAUSES_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_NETWORK_CLOCK_PAUSES_HPP_

namespace prvsly {

/// Seconds before a failed attempt is tried again once the clock has been
/// set: `300`, 5 minutes; also the longest pause before that.
constexpr unsigned kRetrySeconds = 300;
/// Seconds between two settings of the time: `900`, 15 minutes.
constexpr unsigned kRefreshSeconds = 900;
/// Seconds before the first failed attempt after the start is tried again,
/// while the clock has never been set: `2`.
constexpr unsigned kFirstRetrySeconds = 2;
/// The factor the pause grows by after each failure while the clock has
/// never been set: `2`, so `2`, `4`, `8` up to `kRetrySeconds`.
constexpr unsigned kRetryGrowth = 2;

/**
 * @brief The pause after each attempt of the clock's task, which only that
 *        task asks, so it needs no lock.
 */
class ClockPauses {
public:
  /**
   * @brief The pause after an attempt, which also notes whether the clock
   *        has been set.
   * @param set Whether the attempt set the time.
   * @return `kRefreshSeconds` after a success. After a failure,
   *         `kRetrySeconds` once a success came before; before the first
   *         success, `kFirstRetrySeconds` for the first failure and
   *         `kRetryGrowth` times the last pause for each one after it, at
   *         most `kRetrySeconds`.
   */
  [[nodiscard]] unsigned After(bool set) {
    if (set) {
      m_bWasSet = true;
      return kRefreshSeconds;
    }
    if (m_bWasSet) {
      return kRetrySeconds;
    }
    const unsigned pause = m_NextRetrySeconds;
    // The pause is at most kRetrySeconds, so the product cannot wrap (INT30-C).
    const unsigned grown = pause * kRetryGrowth;
    m_NextRetrySeconds = grown < kRetrySeconds ? grown : kRetrySeconds;
    return pause;
  }

private:
  /// Whether an attempt has set the time; `false` at the start.
  bool m_bWasSet = false;
  /// The pause after the next failure before the first success, from
  /// `kFirstRetrySeconds` at the start up to `kRetrySeconds`.
  unsigned m_NextRetrySeconds = kFirstRetrySeconds;
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_NETWORK_CLOCK_PAUSES_HPP_
