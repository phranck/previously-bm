/**
 * @file input.h
 * @brief The keyboards and the mouse, as the emulator takes them.
 *
 * On the Pi, core 0 takes the USB devices' reports in their interrupt and
 * queues them (`input::Keyboards` and `input::Mouse` in
 * `boards/raspberry-pi/input/`); core 1 takes the queued changes here,
 * without waiting. A test build adds the web UI's keyboard and mouse
 * (`interface/test-api/testapi.hpp`). The desktop simulator gives what its
 * script or its live page presses and moves
 * (`boards/desktop/input/sim_input.hpp`).
 *
 * This header is C, for the emulator's C as much as the kernel's C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_HOST_INPUT_H_
#define PRVSLY_HOST_INPUT_H_

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Takes the next keyboard event.
 *
 * On the Pi the USB keyboards' changes come first and a test build's web
 * UI's after them, and core 0's watch hears `ReadingKeys` while it looks
 * (`Core1Stage` in `core/watch/core1_watch.hpp`). The desktop simulator
 * first runs what is due, its script's lines or its live page
 * (`Simulator::Tick`). The emulator takes the events once a tick, as many as
 * its queue has a place for, and leaves the rest for the next tick
 * (`prvsly_next_input_poll` in `emulator/previous/input/input_calls.cpp`):
 * it keeps the power key and F12, the menu key, for itself, and gives every
 * other key to the NeXT, one a tick. While the NeXT is stopped the front end
 * waits for a key through it (`WaitForKey` in
 * `emulator/previous/machine/front_end.cpp`), and the Control Board and its
 * messages read their keys through it (`interface/f12/front/menu_front.cpp`,
 * `interface/f12/front/message_front.cpp`).
 *
 * @param usage Where the key's USB HID usage goes, from `0` to `255`; the
 *        USB keyboards and the test API give `4` and up
 *        (`input::kFirstKeyUsage`). Left as it was without an event.
 * @param pressed Where `1` goes for a key pressed and `0` for one released.
 *        Left as it was without an event.
 * @return `1` with an event, `0` when there are no more.
 */
int prvsly_key_event(int *usage, int *pressed);

/**
 * @brief Whether a key is down.
 * @param usage Its USB HID usage, any; below `0` or above `255` no key is
 *        down.
 * @return `1` if a USB keyboard or, in a test build, the web UI holds it,
 *         and in the desktop simulator if its keyboard does; `0` if not.
 */
int prvsly_key_down(int usage);

/**
 * @brief The modifier keys held.
 *
 * The Control Board reads Shift and Control from it
 * (`interface/f12/front/menu_front.cpp`).
 *
 * @return The USB HID modifier byte, from `0x00` to `0xFF`: bit `0` left
 *         Control, `1` left Shift, `2` left Alt, `3` left GUI, `4` right
 *         Control, `5` right Shift, `6` right Alt and `7` right GUI, as
 *         `core/input/usages.h` names them. A bit is set while any keyboard
 *         holds its key; on the Pi a test build adds the web UI's.
 */
unsigned prvsly_key_modifiers(void);

/**
 * @brief How far the mice moved since the last call, and their buttons.
 *
 * On the Pi the USB mice count as one (`input::Mouse::Take`), and a test
 * build adds the web UI's movement and buttons. The emulator gives the
 * movement and the left and right button to the NeXT (`GiveMouse` in
 * `emulator/previous/input/input_calls.cpp`).
 *
 * @param dx Where the movement rightwards goes, in the mouse's counts,
 *        negative leftwards.
 * @param dy Where the movement downwards goes, in the mouse's counts,
 *        negative upwards.
 * @param buttons Where the buttons held go, from `0` to `7`
 *        (`input::kMouseButtons`): bit `0` left, `1` right, `2` middle.
 * @return `1` with a mouse, and `0` without one, and the emulator then uses
 *         none of the three. A test build on the Pi always has the web UI's
 *         mouse. The desktop simulator has one once its script or its live
 *         page has used it.
 */
int prvsly_mouse_read(int *dx, int *dy, int *buttons);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_HOST_INPUT_H_ */
