/**
 * @file turn.hpp
 * @brief Something that one core uses at a time, without waiting where it
 *        need not.
 *
 * The log file is written by core 3 once the emulator runs, by core 0 as the
 * Pi starts, and by the core that panics (`boards/raspberry-pi/log/log_device.hpp`).
 * A `Turn` says which of them has it: `TryTake()` gets it only if nobody has
 * it, `Take()` waits for it, `TakeUntil()` waits for it until its wait is
 * over, and the turn is given back when the `Turn` ends. The flag is an
 * atomic with acquire and release, so what one holder wrote is seen by the
 * next (SEI CERT CON02-C).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_CONCURRENCY_TURN_HPP_
#define PRVSLY_CORE_CONCURRENCY_TURN_HPP_

#include <atomic>

namespace prvsly {

/**
 * @brief A core's turn at what a flag guards, given back when it ends.
 *
 * The log device guards its file with one flag (`LogDevice`'s `m_FileTurn`
 * in `boards/raspberry-pi/log/log_device.cpp`). `SetDestination()` and
 * `Close()` wait for the turn; `Drain()` and `Flush()` leave their work for
 * later while another core has it; `FlushAfterPanic()` waits for it a while,
 * as the core that panicked may hold it itself.
 */
class Turn {
public:
  /**
   * @brief Takes the turn if nobody has it.
   * @param busy The flag that is set while somebody has the turn: clear when
   *             nobody has it, and set from here on if this call takes it.
   * @return The turn; `Held()` is `true` if it was taken, and `false` if
   *         somebody had it, who keeps it.
   */
  [[nodiscard]] static Turn TryTake(std::atomic_flag &busy) {
    return Turn(busy, !busy.test_and_set(std::memory_order_acquire));
  }

  /**
   * @brief Takes the turn, waiting until whoever has it gives it back.
   *
   * It spins: the holder writes a piece of a file at most, and the waiter
   * has nothing else to do meanwhile.
   *
   * @param busy The flag that is set while somebody has the turn: clear or
   *             set, and set from here on.
   * @return The turn, held.
   */
  [[nodiscard]] static Turn Take(std::atomic_flag &busy) {
    while (busy.test_and_set(std::memory_order_acquire)) {
    }
    return Turn(busy, true);
  }

  /**
   * @brief Takes the turn, waiting until whoever has it gives it back or the
   *        wait is over, whichever comes first.
   *
   * It spins as `Take()` does and asks @p over after each look that found the
   * turn taken, so a holder that never gives it back, such as the caller
   * itself, costs no more than the wait.
   *
   * @tparam Over A callable without arguments that returns `bool`.
   * @param busy The flag that is set while somebody has the turn: clear or
   *             set, and set from here on if this call takes it.
   * @param over Whether the wait is over: `true` ends it without the turn,
   *             `false` looks again. It is not asked where the first look
   *             finds the turn free.
   * @return The turn; `Held()` is `true` if it was taken, and `false` if the
   *         wait was over first, and then the holder keeps it.
   */
  template <typename Over>
  [[nodiscard]] static Turn TakeUntil(std::atomic_flag &busy, Over over) {
    while (busy.test_and_set(std::memory_order_acquire)) {
      if (over()) {
        return Turn(busy, false);
      }
    }
    return Turn(busy, true);
  }

  /** @brief Gives the turn back by clearing its flag, if it was taken. */
  ~Turn() {
    if (m_pBusy != nullptr) {
      m_pBusy->clear(std::memory_order_release);
    }
  }

  Turn(const Turn &) = delete;
  Turn &operator=(const Turn &) = delete;
  Turn(Turn &&) = delete;
  Turn &operator=(Turn &&) = delete;

  /**
   * @brief Whether this core has the turn.
   * @return `true` if it was taken, `false` if somebody else had it.
   */
  [[nodiscard]] bool Held() const { return m_pBusy != nullptr; }

private:
  /**
   * @brief A turn, taken or not.
   * @param busy The flag that guards it.
   * @param held `true` if the turn was taken, so the end clears @p busy;
   *             `false` if not, so the end leaves it alone.
   */
  Turn(std::atomic_flag &busy, bool held) : m_pBusy(held ? &busy : nullptr) {}

  /// The flag to clear at the end, or `nullptr` if the turn was not taken.
  std::atomic_flag *m_pBusy;
};

}  // namespace prvsly

#endif  // PRVSLY_CORE_CONCURRENCY_TURN_HPP_
