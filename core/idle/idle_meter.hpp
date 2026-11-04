/**
 * @file idle_meter.hpp
 * @brief How long a core has waited, kept by the core itself and read by any other.
 *
 * A core that has nothing to do waits for an interrupt, and the time it
 * waits is the time it is not busy. The core says when it begins and ends a
 * wait, and any core can ask how long it has waited up to a moment, which
 * with the time since the start is how busy the core was. The admin shows it
 * per core (`core/idle/core_meters.hpp`).
 *
 * The state is one 64-bit word, so a reader never sees half an update and no
 * fence is needed. While the core waits the word holds the moment the wait
 * would have begun had the core never been busy (`now` less the idle time so
 * far), so the idle time up to any later moment is a subtraction; while it is
 * busy the word holds the idle time itself. Pure, so `idle_meter_test.cpp`
 * tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_IDLE_IDLE_METER_HPP_
#define PRVSLY_CORE_IDLE_IDLE_METER_HPP_

#include <algorithm>
#include <atomic>
#include <cstdint>

namespace prvsly {

/** @brief The time one core has waited, from the clock's start. */
class IdleMeter {
public:
  /**
   * @brief The core itself: it begins to wait.
   * @param now The clock's ticks at this moment; any unit, as long as every call uses the same one and the clock only goes forward.
   *
   * Does nothing for a core that already waits, so the wait keeps its first beginning.
   */
  void BeginIdle(std::uint64_t now) {
    const std::uint64_t state = m_State.load(std::memory_order_relaxed);
    if ((state & kIdleFlag) != 0) {
      return;
    }
    const std::uint64_t idle_so_far = std::min(state, now);
    m_State.store(kIdleFlag | (now - idle_so_far), std::memory_order_release);
  }

  /**
   * @brief The core itself: it stops waiting.
   * @param now The clock's ticks at this moment, in the unit `BeginIdle()` takes.
   *
   * Does nothing for a core that does not wait.
   */
  void EndIdle(std::uint64_t now) {
    const std::uint64_t state = m_State.load(std::memory_order_relaxed);
    if ((state & kIdleFlag) == 0) {
      return;
    }
    const std::uint64_t anchor = state & ~kIdleFlag;
    m_State.store(now > anchor ? now - anchor : 0, std::memory_order_release);
  }

  /**
   * @brief Any core: how long the core has waited up to a moment.
   * @param now The clock's ticks at the moment asked about, in the unit `BeginIdle()` takes. A moment before the core's last change counts the wait up to that change.
   * @return The ticks the core has waited, from `0` up; never more than @p now when the core has only run on the same clock.
   */
  [[nodiscard]] std::uint64_t IdleAt(std::uint64_t now) const {
    const std::uint64_t state = m_State.load(std::memory_order_acquire);
    if ((state & kIdleFlag) == 0) {
      return state;
    }
    const std::uint64_t anchor = state & ~kIdleFlag;
    return now > anchor ? now - anchor : 0;
  }

private:
  /// The place of the state's top bit: `63`.
  static constexpr unsigned kIdleFlagBit = 63;

  /// The top bit of the state: set while the core waits, when the rest is the anchor; clear while it runs, when the rest is the idle time.
  static constexpr std::uint64_t kIdleFlag = std::uint64_t{1} << kIdleFlagBit;

  std::atomic<std::uint64_t> m_State{0};  ///< The core's idle time, or its anchor while it waits (see `kIdleFlag`); `0` at the start, which is a core that has run and never waited.
};

}  // namespace prvsly

#endif  // PRVSLY_CORE_IDLE_IDLE_METER_HPP_
