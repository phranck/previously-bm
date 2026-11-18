/**
 * @file sim_input.hpp
 * @brief The desktop simulator's keyboard and mouse: what a script or the
 *        live page presses and moves, as the emulator takes it.
 *
 * Only the emulator's thread uses it: a script runs on that thread between
 * the emulator's frames, and so does the live page's input
 * (`boards/desktop/live/live_server.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_DESKTOP_INPUT_SIM_INPUT_HPP_
#define PRVSLY_BOARDS_DESKTOP_INPUT_SIM_INPUT_HPP_

#include "core/concurrency/spsc_queue.hpp"
#include "core/input/held_keys.hpp"
#include "core/input/mouse_motion.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace prvsly::desktop {

/**
 * @brief The keys pressed and the mouse moved, until the emulator takes them.
 *
 * The simulator holds one (`Simulator::Input()` in
 * `boards/desktop/simulator/simulator.hpp`). A script's `key` and `mouse`
 * lines, its typed text (`Typist`) and the live page's server (`LiveServer`)
 * fill it; the emulator empties it through `prvsly_key_event()`,
 * `prvsly_key_down()`, `prvsly_key_modifiers()` and `prvsly_mouse_read()`
 * (`boards/desktop/simulator/host_entry.cpp`).
 */
class SimInput {
public:
  /// The key queue's places: `1024`, so it holds `1023` key changes not taken
  /// yet, one place staying free (`input::SpscQueue`). Each time the
  /// emulator looks it takes as many changes as its own queue has a place
  /// for (`prvsly_key_event()`, `prvsly::KeyQueue::Fill`), and its queue
  /// gives the NeXT one a tick, so this queue fills only once more than
  /// `1023` changes wait behind those; `Push()` then loses the change.
  static constexpr std::size_t kQueuePlaces = 1024;

  /**
   * @brief Queues a key pressed or released.
   *
   * Nothing counts as held until the emulator takes the change (`Next()`).
   *
   * @param change The key, any usage from `0` to `255`, and how. A script's
   *        `key` line passes usages below `input::kUsageCount` only, and the
   *        live page's keys keep their low byte (`kUsageMask` in
   *        `boards/desktop/live/live_server.cpp`).
   * @return `true` once queued; `false` if the queue is full, and the change
   *         is lost. Every caller leaves the answer aside, as a keyboard
   *         loses a key it has no room for.
   */
  bool Push(const input::KeyChange &change) { return m_Keys.Push(change); }

  /**
   * @brief Takes the next key change, which then counts as held or not.
   * @return The oldest change, which `Down()` and `Modifiers()` see from now
   *         on, or `std::nullopt` while none is queued. `prvsly_key_event()`
   *         gives it to the emulator.
   */
  std::optional<input::KeyChange> Next();

  /**
   * @brief Whether a key is held, as the changes taken so far say.
   * @param usage Its USB HID usage, any; outside `0` to `255` none is held.
   * @return `true` if it is, `false` if not. The menu's key repeat asks it
   *         through `prvsly_key_down()`.
   */
  [[nodiscard]] bool Down(unsigned usage) const { return m_Held.Down(usage); }

  /**
   * @brief The modifier byte, as the changes taken so far say.
   * @return One bit a modifier held, left control in bit `0`, from `0x00`
   *         to `0xFF` (`input::HeldKeys::Modifiers()`). The menu reads Shift
   *         and Control from it through `prvsly_key_modifiers()`.
   */
  [[nodiscard]] std::uint8_t Modifiers() const { return m_Held.Modifiers(); }

  /**
   * @brief The mouse moves, and its buttons are as given.
   *
   * The movement adds to what was not taken yet; the buttons replace those
   * before. From the first call on, `TakeMouse()` has a mouse to give.
   *
   * @param motion How far, rightwards and downwards, any counts, and the
   *        buttons held: bit `0` left, `1` right, `2` middle. Only the bits of
   *        `input::kMouseButtons`, `0x7`, are kept. A script's `mouse` line
   *        and the live page's server pass it.
   */
  void Move(const input::MouseMotion &motion);

  /**
   * @brief Takes how far the mouse moved since the last time, and its buttons.
   * @return The movement, which starts again from `0`, and the buttons, which
   *         stay; `std::nullopt` if the mouse has never been used, as with no
   *         mouse plugged in, and `prvsly_mouse_read()` then answers `0`, so
   *         the emulator uses none.
   */
  std::optional<input::MouseMotion> TakeMouse();

private:
  /// The key changes not taken yet, up to `kQueuePlaces` less one; empty at
  /// the start.
  input::SpscQueue<input::KeyChange, kQueuePlaces> m_Keys;
  /// The keys held, as the changes taken say; none at the start.
  input::HeldKeys m_Held;
  /// The movement not taken yet, and the buttons last given; `0` and none at
  /// the start.
  input::MouseMotion m_Mouse;
  /// Whether the mouse was ever moved; `false` at the start, `true` from the
  /// first `Move()` on.
  bool m_bMouseUsed = false;
};

}  // namespace prvsly::desktop

#endif  // PRVSLY_BOARDS_DESKTOP_INPUT_SIM_INPUT_HPP_
