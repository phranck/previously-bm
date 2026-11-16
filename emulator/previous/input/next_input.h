/**
 * @file next_input.h
 * @brief The keyboards and the mouse, given to the NeXT.
 *
 * The front end polls them once a tick of the emulator's 200 a second
 * (Previous's `GuiEvent_EventHandler()`, in
 * `emulator/previous/machine/front_end.cpp`): the keys pressed and the
 * mouse's moves since go to the NeXT's keyboard and mouse
 * (`input_calls.cpp`). The menu key and the power key are not the NeXT's:
 * they ask for the menu and to switch off.
 *
 * Only the emulator's thread calls these. The admin's keys for the NeXT come
 * as requests the emulator takes up at its next tick
 * (`emulator/previous/machine/next_machine.h`).
 *
 * This header is C, for the emulator's C as much as its C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_INPUT_NEXT_INPUT_H_
#define PRVSLY_EMULATOR_PREVIOUS_INPUT_NEXT_INPUT_H_

#include "core/input/usages.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The key that opens the menu: `PRVSLY_USAGE_F12`, `0x45`, as F12 opens
 *  Previous's own settings. `prvsly_next_input_poll()` keeps it from the
 *  NeXT and notes the press for `prvsly_next_menu_requested()`, and while
 *  the NeXT is stopped it opens the menu from the front end's wait
 *  (`WaitForKey` in `emulator/previous/machine/front_end.cpp`). */
#define PRVSLY_MENU_KEY PRVSLY_USAGE_F12

/**
 * @brief Gives the NeXT the next key waiting, and the mouse's move and
 *        buttons since the last poll.
 *
 * It takes the key events waiting (`prvsly_key_event` in `host/input.h`)
 * while the queue has a place for them (`prvsly::KeyQueue::Fill`), and the
 * rest wait where they are until the next poll. A press of
 * `PRVSLY_USAGE_POWER` or `PRVSLY_MENU_KEY` is noted for
 * `prvsly_next_power_requested()` or `prvsly_next_menu_requested()`, and
 * their releases are dropped. Every other key below `input::kUsageCount`
 * joins the queue, and the NeXT gets the first one waiting: every tick on
 * its own keyboard, every third tick on Apple's (`prvsly::KeyQueue`).
 */
void prvsly_next_input_poll(void);

/**
 * @brief Whether the menu key was pressed since the last call.
 *
 * The front end opens the menu, the NeXT paused, when it was (`Tick` in
 * `emulator/previous/machine/front_end.cpp`).
 *
 * @return `1` if it was, and then `0` until it is pressed again; `0` if
 *         not.
 */
int prvsly_next_menu_requested(void);

/**
 * @brief Whether the power key was pressed since the last call.
 *
 * The front end then asks to switch off
 * (`prvsly_next_press_power()` in `GuiEvent_EventHandler`),
 * which asks the NeXT first while it runs.
 *
 * @return `1` if it was, and then `0` until it is pressed again; `0` if
 *         not.
 */
int prvsly_next_power_requested(void);

/**
 * @brief Lets go of every key the NeXT holds, before the menu takes the
 *        keyboard: the keys waiting are forgotten, and the releases wait
 *        their turn as any other key.
 *
 * The front end calls it before it opens the menu and once a key ends its
 * wait to restart the NeXT (`Tick` and `WaitToRestart` in
 * `emulator/previous/machine/front_end.cpp`).
 */
void prvsly_next_release_keys(void);

/**
 * @brief Presses the NeXT's power key and lets it go, as F10 does, so the
 *        NeXT asks whether to switch itself off: NeXTSTEP in its Power panel,
 *        the ROM monitor with "really power down?".
 *
 * The press and the release join the queue behind the keys waiting, and go
 * to the NeXT as `prvsly_next_input_poll()` gives it keys; a queue without
 * a place for both takes neither (`prvsly_next_tap_key()`). The machine
 * presses it before the Pi switches off or restarts, and for the admin's
 * kiosk (`HandleRequests` in `emulator/previous/machine/requests.cpp`).
 */
void prvsly_next_press_power_key(void);

/**
 * @brief Presses a key and lets it go, as somebody typing it would.
 *
 * The press and the release join the queue behind the keys waiting, and go
 * to the NeXT as `prvsly_next_input_poll()` gives it keys. A queue without
 * a place for both takes neither, so the key never stays down
 * (`prvsly::KeyQueue::PushAll`). The machine answers NeXTSTEP's Power panel
 * so, with `PRVSLY_USAGE_RETURN` for its default button, also for the
 * admin's kiosk (`AnswerPowerPanel()` in
 * `emulator/previous/machine/requests.cpp`).
 *
 * @param usage The key's USB HID usage, from `0` to `input::kUsageCount`
 *        less one; any other is dropped.
 */
void prvsly_next_tap_key(int usage);

#ifdef __cplusplus
}
#endif

#endif /* PRVSLY_EMULATOR_PREVIOUS_INPUT_NEXT_INPUT_H_ */
