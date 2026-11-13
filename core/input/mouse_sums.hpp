/**
 * @file mouse_sums.hpp
 * @brief A mouse's movement, added up on one core and taken on another, and
 *        the buttons it holds.
 *
 * The USB mouse's interrupt on core 0 adds each report (`Mouse` in
 * `boards/raspberry-pi/input/mouse.hpp`), and a test build's mouse route adds
 * each request (`TestApiMouse()` in `interface/test-api/testapi.hpp`), while
 * the emulator takes the sums at its next read of the mouse
 * (`prvsly_mouse_read` in `boards/raspberry-pi/kernel/host_entry.cpp`).
 *
 * Each sum is one atomic, added to and taken whole, so no movement is lost
 * or counted twice. The buttons are stored with release after the movement
 * and loaded with acquire as the sums are taken (SEI CERT CON02-C). A take may
 * find `dx` from one add and `dy` from the next; the next take finds the rest.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_INPUT_MOUSE_SUMS_HPP_
#define PRVSLY_CORE_INPUT_MOUSE_SUMS_HPP_

#include "core/input/mouse_motion.hpp"

#include <atomic>

namespace input {

/** @brief The movement not taken yet, and the buttons held. */
class MouseSums {
public:
  /**
   * @brief Adds a movement and holds buttons: any core.
   * @param motion The movement, added to what `Take()` has not taken, and the
   *        buttons held from now on, within `kMouseButtons`.
   */
  void Add(const MouseMotion &motion) {
    m_nDx.fetch_add(motion.dx, std::memory_order_relaxed);
    m_nDy.fetch_add(motion.dy, std::memory_order_relaxed);
    m_nButtons.store(motion.buttons, std::memory_order_release);
  }

  /**
   * @brief The movement waiting, left in place: any core.
   * @return The sums `Take()` would give now, and the buttons held.
   */
  [[nodiscard]] MouseMotion Waiting() const {
    return {.dx = m_nDx.load(std::memory_order_relaxed),
            .dy = m_nDy.load(std::memory_order_relaxed),
            .buttons = m_nButtons.load(std::memory_order_acquire)};
  }

  /**
   * @brief Takes the movement and reads the buttons: the emulator's core.
   * @return The movement since the last take, after which the sums start
   *         again from `0`, and the buttons, which stay held.
   */
  [[nodiscard]] MouseMotion Take() {
    return {.dx = m_nDx.exchange(0, std::memory_order_relaxed),
            .dy = m_nDy.exchange(0, std::memory_order_relaxed),
            .buttons = m_nButtons.load(std::memory_order_acquire)};
  }

  /** @brief Lets every button go, as when the mouse is gone: any core. */
  void ReleaseButtons() { m_nButtons.store(0, std::memory_order_release); }

private:
  /// Rightwards since the last `Take()`, in the mouse's counts, any `int`,
  /// which wraps; `0` at the start.
  std::atomic<int> m_nDx{0};
  /// Downwards since then, likewise; `0` at the start.
  std::atomic<int> m_nDy{0};
  /// The buttons held, within `kMouseButtons`; `0`, none, at the start and
  /// after `ReleaseButtons()`.
  std::atomic<unsigned> m_nButtons{0};
};

}  // namespace input

#endif  // PRVSLY_CORE_INPUT_MOUSE_SUMS_HPP_
