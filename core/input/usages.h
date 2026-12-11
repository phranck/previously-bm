/**
 * @file usages.h
 * @brief The USB HID keyboard usages that code names by themselves, and
 *        the bits of a keyboard's modifier byte.
 *
 * The usages are those of the HID Usage Tables' Keyboard/Keypad page
 * (`0x07`). Tables that turn every key into another machine's keep their
 * own rows; these are the keys something does by name: the Control Board's keys,
 * the power key, Caps Lock and the first modifier. Every usage is a fixed
 * value of that page, so another value names another key.
 *
 * Both emulated keyboards, the NeXT's own and Apple's ADB keyboard, take a
 * usage as the key in its place (`emulator/previous/input/key_codes.cpp`),
 * and the Control Board and its messages as their own keys
 * (`interface/f12/menu_input.hpp`, `interface/f12/menu_message.hpp`), which
 * say what each key does where the focus is.
 *
 * This header is C, for the emulator's C as much as the kernel's C++.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_INPUT_USAGES_H_
#define PRVSLY_CORE_INPUT_USAGES_H_

/** @name Keys, by USB HID usage. */
/** @{ */
/** Return: `0x28`. Return on both emulated keyboards and in the Control Board,
 *  and the key a line break is typed with on a US keyboard
 *  (`core/input/us_layout.hpp`). */
#define PRVSLY_USAGE_RETURN       0x28
/** Escape: `0x29`. Escape on both emulated keyboards, and back in the F12
 *  menu. */
#define PRVSLY_USAGE_ESCAPE       0x29
/** Backspace, "Delete" on a Mac: `0x2A`. Delete on both emulated keyboards,
 *  and in an entry of the Control Board the key that deletes the last
 *  character. */
#define PRVSLY_USAGE_BACKSPACE    0x2A
/** Tab: `0x2B`. Tab on both emulated keyboards, and in the Control Board the next
 *  control, or with Shift held the one before
 *  (`interface/f12/menu_input.hpp`). */
#define PRVSLY_USAGE_TAB          0x2B
/** The space bar: `0x2C`. Space on both emulated keyboards, and in the F12
 *  menu the key that turns a switch over or presses the button with the
 *  focus. */
#define PRVSLY_USAGE_SPACE        0x2C
/** Caps Lock: `0x39`. The NeXT's own keyboard has none, so each press turns
 *  a held Shift on or off (`GiveNextKey` in
 *  `emulator/previous/input/input_calls.cpp`); Apple's keyboard gets its
 *  Caps Lock. */
#define PRVSLY_USAGE_CAPS_LOCK    0x39
/** F10: `0x43`. The power key on both emulated keyboards, which asks
 *  NeXTSTEP to shut down (`emulator/previous/input/key_codes.cpp`); the
 *  machine presses it for the NeXT before the Pi switches off or restarts
 *  (`prvsly_next_press_power_key()` in `emulator/previous/input/next_input.h`).
 *  In the Control Board it moves the focus between the key window and the menu
 *  (`interface/f12/menu_input.hpp`), and the NeXT does not get it there. */
#define PRVSLY_USAGE_F10          0x43
/** F12: `0x45`. It opens the Control Board (`PRVSLY_MENU_KEY` in
 *  `emulator/previous/input/next_input.h`), also over a message, and closes
 *  the menu wherever its focus is; the NeXT never gets it. */
#define PRVSLY_USAGE_F12          0x45
/** Home: `0x4A`. Volume up on both emulated keyboards. */
#define PRVSLY_USAGE_HOME         0x4A
/** Page Up: `0x4B`. Brightness up on both emulated keyboards. */
#define PRVSLY_USAGE_PAGE_UP      0x4B
/** Delete, which deletes forward: `0x4C`. The power key on both emulated
 *  keyboards, and in an entry of the Control Board the key that empties it. */
#define PRVSLY_USAGE_DELETE       0x4C
/** End: `0x4D`. Volume down on both emulated keyboards. */
#define PRVSLY_USAGE_END          0x4D
/** Page Down: `0x4E`. Brightness down on both emulated keyboards. */
#define PRVSLY_USAGE_PAGE_DOWN    0x4E
/** The right arrow: `0x4F`, on both emulated keyboards and in the F12
 *  menu. */
#define PRVSLY_USAGE_RIGHT        0x4F
/** The left arrow: `0x50`, on both emulated keyboards and in the Control Board. */
#define PRVSLY_USAGE_LEFT         0x50
/** The down arrow: `0x51`, on both emulated keyboards and in the Control Board. */
#define PRVSLY_USAGE_DOWN         0x51
/** The up arrow: `0x52`, on both emulated keyboards and in the Control Board. */
#define PRVSLY_USAGE_UP           0x52
/** The keypad's Enter: `0x58`. The keypad's Enter on both emulated
 *  keyboards, and Return in the Control Board. */
#define PRVSLY_USAGE_KEYPAD_ENTER 0x58
/** Power: `0x66`; the Pi 400 sends it for Fn+F10. It asks for Shut Down,
 *  during play (`prvsly_next_input_poll` in
 *  `emulator/previous/input/input_calls.cpp`) and in the Control Board, as its
 *  Power Off does, and the NeXT never gets it. */
#define PRVSLY_USAGE_POWER        0x66
/** Left Control, the first modifier: `0xE0`. The other seven follow in the
 *  modifier byte's order, up to `0xE7`, so a modifier's usage is this plus
 *  its bit's number (`kFirstModifierUsage` in `core/input/held_keys.hpp`,
 *  `ModifierUsage` in `emulator/previous/input/key_codes.cpp`). */
#define PRVSLY_USAGE_LEFT_CONTROL 0xE0
/** Left Shift, the second modifier: `0xE1`. The desktop simulator holds it
 *  to type a shifted character (`boards/desktop/input/us_typing.cpp`). */
#define PRVSLY_USAGE_LEFT_SHIFT   0xE1
/** @} */

/** @name A keyboard's modifier byte, one bit a modifier.
 *
 * Bits `0` to `7`, in the order of the modifiers' usages from
 * `PRVSLY_USAGE_LEFT_CONTROL`. The NeXT's own keyboard takes them as its
 * modifier bits, and Apple's as its modifier keys (`NextModifiers` and
 * `AppleKey` in `emulator/previous/input/key_codes.cpp`). Where Previous's
 * setting swaps Command and Alternate, the Windows keys and the Alt keys
 * trade places on both. */
/** @{ */
/** Left Control: bit `0`, `0x01`. Control on the NeXT's keyboard, and the
 *  left Control key on Apple's. */
#define PRVSLY_MODIFIER_LEFT_CONTROL  0x01U
/** Left Shift: bit `1`, `0x02`. The NeXT's left Shift, which Caps Lock also
 *  holds, and the left Shift on Apple's keyboard. */
#define PRVSLY_MODIFIER_LEFT_SHIFT    0x02U
/** Left Alt, Option on a Mac: bit `2`, `0x04`. The NeXT's left Alternate,
 *  or its left Command when swapped; Option on Apple's keyboard, or the
 *  Apple key when swapped. */
#define PRVSLY_MODIFIER_LEFT_ALT      0x04U
/** Left Windows key, Command on a Mac: bit `3`, `0x08`. The NeXT's left
 *  Command, or its left Alternate when swapped; the Apple key on Apple's
 *  keyboard, or Option when swapped. */
#define PRVSLY_MODIFIER_LEFT_GUI      0x08U
/** Right Control: bit `4`, `0x10`. Control on the NeXT's keyboard, and Help
 *  on Apple's. */
#define PRVSLY_MODIFIER_RIGHT_CONTROL 0x10U
/** Right Shift: bit `5`, `0x20`. The NeXT's right Shift, and the left Shift
 *  on Apple's keyboard. */
#define PRVSLY_MODIFIER_RIGHT_SHIFT   0x20U
/** Right Alt: bit `6`, `0x40`. The NeXT's right Alternate, or its right
 *  Command when swapped; on Apple's keyboard as `PRVSLY_MODIFIER_LEFT_ALT`. */
#define PRVSLY_MODIFIER_RIGHT_ALT     0x40U
/** Right Windows key: bit `7`, `0x80`. The NeXT's right Command, or its
 *  right Alternate when swapped; on Apple's keyboard as
 *  `PRVSLY_MODIFIER_LEFT_GUI`. */
#define PRVSLY_MODIFIER_RIGHT_GUI     0x80U
/** @} */

#endif /* PRVSLY_CORE_INPUT_USAGES_H_ */
