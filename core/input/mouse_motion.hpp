/**
 * @file mouse_motion.hpp
 * @brief How far a mouse moved, and its buttons.
 *
 * What the USB mice (`boards/raspberry-pi/input/mouse.hpp`), a test build's
 * test route's mouse (`interface/test-api/testapi.hpp`) and the desktop simulator
 * (`boards/desktop/input/sim_input.hpp`) give the emulator, as
 * `prvsly_mouse_read()` (`host/input.h`) passes it on.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_INPUT_MOUSE_MOTION_HPP_
#define PRVSLY_CORE_INPUT_MOUSE_MOTION_HPP_

namespace input {

/// All three buttons: `0x7`, bit `0` left, bit `1` right and bit `2`
/// middle. The USB mouse and the desktop simulator keep only these bits of
/// what they are given (`Mouse::StatusHandler` in
/// `boards/raspberry-pi/input/mouse.cpp`, `SimInput::Move`), and the test
/// API's mouse request takes buttons from `0` to it
/// (`TestApiMouse()` in `interface/test-api/testapi.hpp`). The NeXT gets
/// the left and the right button (`GiveMouse` in
/// `emulator/previous/input/input_calls.cpp`).
constexpr unsigned kMouseButtons = 0x7;

/**
 * @brief Movement since the last look, and the buttons held.
 *
 * On the Pi, a test build adds the test route's movement to the USB mouse's and
 * joins their buttons (`prvsly_mouse_read` in
 * `boards/raspberry-pi/kernel/host_entry.cpp`). The emulator scales the
 * movement to the NeXT's mouse, or gives it as it is to Previous's tablet
 * (`GiveMouse`).
 */
struct MouseMotion {
  /// Rightwards, in the mouse's counts, negative leftwards; `0` by default.
  int dx = 0;
  /// Downwards, in the mouse's counts, negative upwards; `0` by default.
  int dy = 0;
  /// The buttons held, within `kMouseButtons`; `0`, none, by default.
  unsigned buttons = 0;
};

}  // namespace input

#endif  // PRVSLY_CORE_INPUT_MOUSE_MOTION_HPP_
