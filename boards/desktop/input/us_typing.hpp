/**
 * @file us_typing.hpp
 * @brief Text typed on a US keyboard, a key at a time, for the desktop
 *        simulator's scripts (`type`).
 *
 * Each key is held for three frames and let go for three, about as fast as
 * a quick typist, and slow enough for the NeXT's keyboard to see every key.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_DESKTOP_INPUT_US_TYPING_HPP_
#define PRVSLY_BOARDS_DESKTOP_INPUT_US_TYPING_HPP_

#include "boards/desktop/input/sim_input.hpp"

#include <cstddef>
#include <string>
#include <string_view>

namespace prvsly::desktop {

/**
 * @brief Types a text, a key at a time.
 *
 * The simulator holds one (`Simulator::m_Typist`), starts it for a script's
 * `type` line and steps it at each display refresh (`Simulator::Tick` in
 * `boards/desktop/simulator/simulator.cpp`). The live mode doesn't type.
 */
class Typist {
public:
  /**
   * @brief Starts typing a text, in place of what was left to type.
   *
   * A key held from the text before stays held, since its release is not
   * sent.
   *
   * @param text The text, any; `"\n"`, a backslash and an n, is Return, as
   *        in a script, and a character the keyboard can't type is left out.
   *        Empty types nothing.
   */
  void Start(std::string_view text);

  /**
   * @brief Presses or lets go of the next key, once a frame.
   *
   * After a press or a release it waits `kFramesBetweenSteps` frames
   * (`us_typing.cpp`), so a key is held for three frames and let go for
   * three. A capital or an upper symbol has left Shift pressed just before
   * it and let go just after it. Does nothing once the text is typed.
   *
   * @param input Where the keys go; a full queue loses a change
   *        (`SimInput::Push()`).
   */
  void Step(SimInput &input);

  /**
   * @brief Whether there is something left to type.
   * @return `true` while a character's key is still to be pressed or let go,
   *         `false` once all are, and before the first `Start()`.
   */
  [[nodiscard]] bool Typing() const { return m_nPosition < m_Keys.size(); }

private:
  /// The characters to type, only those `input::UsKey()` has a key for
  /// (`core/input/us_layout.hpp`), with a
  /// script's `"\n"` as `'\n'`; empty at the start.
  std::string m_Keys;
  /// The character being typed, from `0` up to the size of `m_Keys`, which
  /// means done; `0` at the start and after `Start()`.
  std::size_t m_nPosition = 0;
  /// Whether its key is held; `false` at the start and after `Start()`.
  bool m_bHeld = false;
  /// The frames until the next press or release, from `0` to
  /// `kFramesBetweenSteps`; `0`, at once, at the start and after `Start()`.
  unsigned m_nWait = 0;
};

}  // namespace prvsly::desktop

#endif  // PRVSLY_BOARDS_DESKTOP_INPUT_US_TYPING_HPP_
