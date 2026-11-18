/**
 * @file us_layout.hpp
 * @brief The US keyboard's layout: the key a character is typed with, and
 *        the character a key types.
 *
 * The desktop simulator types a script's text with it
 * (`boards/desktop/input/us_typing.hpp`), and the F12 menu turns a key into
 * what it types into an entry (`interface/f12/front/menu_front.cpp`). One table
 * serves both directions, so the two can't disagree.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_INPUT_US_LAYOUT_HPP_
#define PRVSLY_CORE_INPUT_US_LAYOUT_HPP_

#include <cstdint>
#include <optional>

namespace prvsly::input {

/** @brief The key a character is typed with on a US keyboard. */
struct TypedKey {
  /// The key's USB HID usage: `0x04` to `0x1D` for the letters, `0x1E` to
  /// `0x27` for the digits' row, `0x28` for Return, `0x2C` for the space bar,
  /// and `0x2D` to `0x38` for the symbol keys; `0`, no key, by default.
  std::uint8_t usage = 0;
  /// Whether Shift is held with it: `true` for a capital and a symbol on a
  /// key's upper half, `false`, the default, otherwise.
  bool shift = false;
};

/**
 * @brief The key that types a character on a US keyboard.
 * @param character Any character. A letter, a digit, a space, `'\n'` for
 *        Return, or one of the US keyboard's symbols has a key; a tab, any
 *        other control character and anything outside ASCII have none.
 * @return The key, or `std::nullopt` for a character the keyboard can't
 *         type.
 */
[[nodiscard]] std::optional<TypedKey> UsKey(char character);

/**
 * @brief The character a key types on a US keyboard.
 * @param usage The key's USB HID usage, any.
 * @param shift Whether Shift is held with it.
 * @return The character for a letter's, a digit's, the space bar's or a
 *         symbol's key, as `UsKey()` gives that key for it; `std::nullopt`
 *         for every other key, Return among them, which a field takes as a
 *         key rather than as a character.
 */
[[nodiscard]] std::optional<char> UsCharacter(unsigned usage, bool shift);

}  // namespace prvsly::input

#endif  // PRVSLY_CORE_INPUT_US_LAYOUT_HPP_
