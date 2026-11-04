/**
 * @file key_codes.hpp
 * @brief USB keys as the NeXT's: its own keyboard's key codes and modifier
 *        bits, and those of the Apple keyboard the Turbos take over ADB.
 *
 * Each key is the NeXT's key in the same place, as Previous's SDL front end
 * maps them by scancode (`src/gui-sdl/sdlkeymap.c`). Beyond that:
 *
 *   Control            the NeXT's Control
 *   Windows / Command  Command (Alternate with Previous's `bSwapCmdAlt`)
 *   Alt / Option       Alternate (Command with the swap)
 *   F10 or Delete      Power, which asks NeXTSTEP to shut down
 *   F5 and F6, End and Home        sound volume down and up
 *   F1 and F2, Page Down and Up    brightness down and up
 *
 * The NeXT's own keyboard sends its modifiers as bits with every key
 * (Previous's `kms.c`); Apple's sends them as keys of their own (`adb.c`).
 * Pure tables, so `input_test.cpp` tests them on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_INPUT_KEY_CODES_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_INPUT_KEY_CODES_HPP_

#include <cstdint>
#include <optional>

namespace prvsly {

/**
 * @brief The key of the NeXT's own keyboard a USB key is.
 *
 * The letters, digits, punctuation, arrows and keypad keys are the NeXT's
 * keys in their place; F1, F2, F5, F6 and F10, Page Down, Page Up, End,
 * Home and Delete are the NeXT's brightness, volume and power keys, as the
 * file comment lists; Num Lock is the backquote the NeXT's keypad has
 * there, and the ISO key left of Z is the backslash. `GiveNextKey` in
 * `input_calls.cpp` gives the code to Previous's `kms_keydown` and
 * `kms_keyup`, and the power key, `NEXTKEY_POWER`, `0x58`, asks the NeXT to
 * power down there.
 *
 * @param usage The key's USB HID usage, any; the modifiers and Caps Lock
 *        have none, as they are bits (`NextModifiers()`).
 * @return The NeXT's key code (Previous's `NEXTKEY_*`), or `std::nullopt`
 *         for a key the NeXT has none for, which is then dropped.
 */
[[nodiscard]] std::optional<std::uint8_t> NextKey(unsigned usage);

/**
 * @brief The key of Apple's ADB keyboard a USB key is, the modifiers
 *        included.
 *
 * As `NextKey()`, and besides: Caps Lock is Apple's Caps Lock, the ISO key
 * left of Z is Apple's `<` key, the Menu key and the right Control are
 * Help, both Shifts are the left Shift, the left Control is Control, the
 * Windows keys are the Apple key and the Alt keys Option. `GiveKey` in
 * `input_calls.cpp` gives the code to Previous's `adb_keydown` and
 * `adb_keyup`, where `APPLEKEY_POWER`, `0x7F`, asks the NeXT to power down.
 *
 * @param usage The key's USB HID usage, any.
 * @param swap Whether Command and Alternate are swapped (Previous's
 *        `bSwapCmdAlt`): `true` makes the Windows keys Option and the Alt
 *        keys the Apple key, `false` leaves them.
 * @return The ADB key code (Previous's `APPLEKEY_*`), or `std::nullopt` for
 *         a key the keyboard has none for, which is then dropped.
 */
[[nodiscard]] std::optional<std::uint8_t> AppleKey(unsigned usage, bool swap);

/**
 * @brief The modifier bits the NeXT's own keyboard sends with a key.
 * @param held The USB modifier byte, `0x00` to `0xFF`
 *        (`core/input/usages.h`).
 * @param caps_lock Whether Caps Lock is on, which holds the left Shift, as
 *        Previous has it: the NeXT has no Caps Lock.
 * @param swap Whether Command and Alternate are swapped: `true` makes the
 *        Windows keys Alternate and the Alt keys Command, `false` leaves
 *        them.
 * @return The bits, Previous's `NEXTKEY_MOD_*`: `0x01` Control for either
 *         Control, `0x02` and `0x04` the left and right Shift, `0x08` and
 *         `0x10` the left and right Command, `0x20` and `0x40` the left and
 *         right Alternate; `0` for none.
 */
[[nodiscard]] std::uint8_t NextModifiers(unsigned held, bool caps_lock, bool swap);

}  // namespace prvsly

#endif  // PRVSLY_EMULATOR_PREVIOUS_INPUT_KEY_CODES_HPP_
