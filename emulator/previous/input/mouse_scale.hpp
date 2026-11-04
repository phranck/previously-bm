/**
 * @file mouse_scale.hpp
 * @brief A USB mouse's counts as the NeXT's, scaled as Previous's SDL
 *        front end scales them.
 *
 * Previous's `src/gui-sdl/sdlevent.c` multiplies a move by its `fLinScale`
 * setting, and where `fExpScale` isn't `1` also by (|dx| + |dy|) to the
 * power of `fExpScale` less one, so a move's size changes the scale. What
 * rounding to whole counts loses is kept and added to the next move, so
 * slow moves still arrive. The emulator scales every move for the NeXT's
 * mouse so, and none for Previous's tablet (`GiveMouse` in
 * `input_calls.cpp`). Pure, so `input_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_INPUT_MOUSE_SCALE_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_INPUT_MOUSE_SCALE_HPP_

namespace prvsly {

/** @brief A mouse's move, in whole counts. */
struct MouseMove {
  int dx = 0;  ///< Rightwards, negative leftwards, any `int`; `0` by default, no move.
  int dy = 0;  ///< Downwards, negative upwards, any `int`; `0` by default, no move.
};

/** @brief How a move is scaled. */
struct MouseScaling {
  /// The factor every move is multiplied by, above `0`; `1.0` by default,
  /// the move as it is. The emulator passes Previous's `fLinScale`, `0.01`
  /// to `10.0`, times `0.75` for the NeXT's own mouse or `1.0` for Apple's.
  float linear = 1.0F;
  /// The power of the move's size, less one, it is multiplied by as well;
  /// `1.0` by default, which leaves the size out. Below `1.0` a larger move
  /// is scaled less than a smaller one. The emulator passes Previous's
  /// `fExpScale`, `0.5` to `1.0`, `0.75` by default.
  float exponent = 1.0F;
};

/** @brief Scales a mouse's moves, keeping what rounding loses. */
class MouseScale {
public:
  /**
   * @brief Scales a move.
   * @param move The move, in the USB mouse's counts, any.
   * @param scaling How.
   * @return The move in the NeXT's counts, with what the last moves lost
   *         added, rounded towards `0`, and at most `32767` either way.
   */
  MouseMove Scale(MouseMove move, MouseScaling scaling);

private:
  /// What rounding lost rightwards, above `-1` and below `1`; `0` at the
  /// start. The next move adds it.
  float m_fLeftX = 0.0F;
  /// What it lost downwards, likewise.
  float m_fLeftY = 0.0F;
};

}  // namespace prvsly

#endif  // PRVSLY_EMULATOR_PREVIOUS_INPUT_MOUSE_SCALE_HPP_
