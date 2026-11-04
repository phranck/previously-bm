/**
 * @file key_codes.cpp
 * @brief USB keys as the NeXT's: see `key_codes.hpp`.
 *
 * Each table has one row a key, its USB HID usage (the Keyboard/Keypad
 * page) and the key Previous names for it. A usage stands in a table once,
 * and one without a row has no key there.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/input/key_codes.hpp"

#include "core/input/usages.h"

#include <array>
#include <bit>
#include <cstddef>

// Previous's headers here declare C functions without saying so.
extern "C" {
#include <adb.h>
#include <kms.h>
}

namespace prvsly {

namespace {

/** @brief A USB key and the key it is. */
struct KeyRow {
  std::uint8_t usage = 0;  ///< Its USB HID usage, `0x04` to `0xE5` in the tables; `0` by default.
  std::uint8_t code = 0;   ///< The key code it is, `NEXTKEY_*` or `APPLEKEY_*`; `0` by default.
};

/**
 * @brief The usage of a modifier, which follow each other from left
 *        Control in the order of the modifier byte's bits.
 * @param modifier The modifier's bit, one of the eight
 *        `PRVSLY_MODIFIER_*` (`core/input/usages.h`).
 * @return Its usage, `0xE0` for bit `0` up to `0xE7` for bit `7`.
 */
constexpr std::uint8_t ModifierUsage(unsigned modifier) {
  return static_cast<std::uint8_t>(PRVSLY_USAGE_LEFT_CONTROL + std::countr_zero(modifier));
}

/// The keys of the NeXT's own keyboard, which `NextKey()` looks a usage up
/// in. No modifier and no Caps Lock has a row, as they are bits.
constexpr auto kNextRows = std::to_array<KeyRow>({
    {0x04, NEXTKEY_a},  {0x05, NEXTKEY_b},  {0x06, NEXTKEY_c},  {0x07, NEXTKEY_d},  {0x08, NEXTKEY_e},
    {0x09, NEXTKEY_f},  {0x0A, NEXTKEY_g},  {0x0B, NEXTKEY_h},  {0x0C, NEXTKEY_i},  {0x0D, NEXTKEY_j},
    {0x0E, NEXTKEY_k},  {0x0F, NEXTKEY_l},  {0x10, NEXTKEY_m},  {0x11, NEXTKEY_n},  {0x12, NEXTKEY_o},
    {0x13, NEXTKEY_p},  {0x14, NEXTKEY_q},  {0x15, NEXTKEY_r},  {0x16, NEXTKEY_s},  {0x17, NEXTKEY_t},
    {0x18, NEXTKEY_u},  {0x19, NEXTKEY_v},  {0x1A, NEXTKEY_w},  {0x1B, NEXTKEY_x},  {0x1C, NEXTKEY_y},
    {0x1D, NEXTKEY_z},  {0x1E, NEXTKEY_1},  {0x1F, NEXTKEY_2},  {0x20, NEXTKEY_3},  {0x21, NEXTKEY_4},
    {0x22, NEXTKEY_5},  {0x23, NEXTKEY_6},  {0x24, NEXTKEY_7},  {0x25, NEXTKEY_8},  {0x26, NEXTKEY_9},
    {0x27, NEXTKEY_0},
    {PRVSLY_USAGE_RETURN, NEXTKEY_RETURN},
    {PRVSLY_USAGE_ESCAPE, NEXTKEY_ESC},
    {PRVSLY_USAGE_BACKSPACE, NEXTKEY_DELETE},
    {0x2B, NEXTKEY_TAB},
    {0x2C, NEXTKEY_SPACE},
    {0x2D, NEXTKEY_MINUS},
    {0x2E, NEXTKEY_EQUALS},
    {0x2F, NEXTKEY_OPENBRACKET},
    {0x30, NEXTKEY_CLOSEBRACKET},
    {0x31, NEXTKEY_BACKSLASH},
    {0x33, NEXTKEY_SEMICOLON},
    {0x34, NEXTKEY_QUOTE},
    {0x35, NEXTKEY_BACKQUOTE},
    {0x36, NEXTKEY_COMMA},
    {0x37, NEXTKEY_PERIOD},
    {0x38, NEXTKEY_SLASH},
    {0x3A, NEXTKEY_BRGHTNESS_DOWN},  // F1
    {0x3B, NEXTKEY_BRIGHTNESS_UP},   // F2
    {0x3E, NEXTKEY_VOLUME_DOWN},     // F5
    {0x3F, NEXTKEY_VOLUME_UP},       // F6
    {PRVSLY_USAGE_F10, NEXTKEY_POWER},
    {PRVSLY_USAGE_HOME, NEXTKEY_VOLUME_UP},
    {PRVSLY_USAGE_PAGE_UP, NEXTKEY_BRIGHTNESS_UP},
    {PRVSLY_USAGE_DELETE, NEXTKEY_POWER},
    {PRVSLY_USAGE_END, NEXTKEY_VOLUME_DOWN},
    {PRVSLY_USAGE_PAGE_DOWN, NEXTKEY_BRGHTNESS_DOWN},
    {PRVSLY_USAGE_RIGHT, NEXTKEY_RIGHT_ARROW},
    {PRVSLY_USAGE_LEFT, NEXTKEY_LEFT_ARROW},
    {PRVSLY_USAGE_DOWN, NEXTKEY_DOWN_ARROW},
    {PRVSLY_USAGE_UP, NEXTKEY_UP_ARROW},
    {0x53, NEXTKEY_BACKQUOTE},  // Num Lock, where the NeXT's keypad has its backquote
    {0x54, NEXTKEY_KEYPAD_DIVIDE},
    {0x55, NEXTKEY_KEYPAD_MULTIPLY},
    {0x56, NEXTKEY_KEYPAD_MINUS},
    {0x57, NEXTKEY_KEYPAD_PLUS},
    {PRVSLY_USAGE_KEYPAD_ENTER, NEXTKEY_KEYPAD_ENTER},
    {0x59, NEXTKEY_KEYPAD_1},  {0x5A, NEXTKEY_KEYPAD_2},  {0x5B, NEXTKEY_KEYPAD_3},  {0x5C, NEXTKEY_KEYPAD_4},
    {0x5D, NEXTKEY_KEYPAD_5},  {0x5E, NEXTKEY_KEYPAD_6},  {0x5F, NEXTKEY_KEYPAD_7},  {0x60, NEXTKEY_KEYPAD_8},
    {0x61, NEXTKEY_KEYPAD_9},  {0x62, NEXTKEY_KEYPAD_0},
    {0x63, NEXTKEY_KEYPAD_PERIOD},
    {0x64, NEXTKEY_BACKSLASH},  // the ISO key left of Z
    {0x67, NEXTKEY_KEYPAD_EQUALS},
});

/// The keys of Apple's ADB keyboard, which `AppleKey()` looks a usage up in,
/// but the Windows and Alt keys, which `AppleKey()` gives itself. Unlike
/// `kNextRows` it has Caps Lock, the Menu key (`0x65`), and the Control and
/// Shift keys, the right ones on Help and the left Shift.
constexpr auto kAppleRows = std::to_array<KeyRow>({
    {0x04, APPLEKEY_a}, {0x05, APPLEKEY_b}, {0x06, APPLEKEY_c}, {0x07, APPLEKEY_d}, {0x08, APPLEKEY_e},
    {0x09, APPLEKEY_f}, {0x0A, APPLEKEY_g}, {0x0B, APPLEKEY_h}, {0x0C, APPLEKEY_i}, {0x0D, APPLEKEY_j},
    {0x0E, APPLEKEY_k}, {0x0F, APPLEKEY_l}, {0x10, APPLEKEY_m}, {0x11, APPLEKEY_n}, {0x12, APPLEKEY_o},
    {0x13, APPLEKEY_p}, {0x14, APPLEKEY_q}, {0x15, APPLEKEY_r}, {0x16, APPLEKEY_s}, {0x17, APPLEKEY_t},
    {0x18, APPLEKEY_u}, {0x19, APPLEKEY_v}, {0x1A, APPLEKEY_w}, {0x1B, APPLEKEY_x}, {0x1C, APPLEKEY_y},
    {0x1D, APPLEKEY_z}, {0x1E, APPLEKEY_1}, {0x1F, APPLEKEY_2}, {0x20, APPLEKEY_3}, {0x21, APPLEKEY_4},
    {0x22, APPLEKEY_5}, {0x23, APPLEKEY_6}, {0x24, APPLEKEY_7}, {0x25, APPLEKEY_8}, {0x26, APPLEKEY_9},
    {0x27, APPLEKEY_0},
    {PRVSLY_USAGE_RETURN, APPLEKEY_RETURN},
    {PRVSLY_USAGE_ESCAPE, APPLEKEY_ESC},
    {PRVSLY_USAGE_BACKSPACE, APPLEKEY_DELETE},
    {0x2B, APPLEKEY_TAB},
    {0x2C, APPLEKEY_SPACE},
    {0x2D, APPLEKEY_MINUS},
    {0x2E, APPLEKEY_EQUALS},
    {0x2F, APPLEKEY_OPENBRACKET},
    {0x30, APPLEKEY_CLOSEBRACKET},
    {0x31, APPLEKEY_BACKSLASH},
    {0x33, APPLEKEY_SEMICOLON},
    {0x34, APPLEKEY_QUOTE},
    {0x35, APPLEKEY_BACKQUOTE},
    {0x36, APPLEKEY_COMMA},
    {0x37, APPLEKEY_PERIOD},
    {0x38, APPLEKEY_SLASH},
    {PRVSLY_USAGE_CAPS_LOCK, APPLEKEY_CAPS_LOCK},
    {0x3A, APPLEKEY_BRIGHTNESS_DOWN},  // F1
    {0x3B, APPLEKEY_BRIGHTNESS_UP},    // F2
    {0x3E, APPLEKEY_VOLUME_DOWN},      // F5
    {0x3F, APPLEKEY_VOLUME_UP},        // F6
    {PRVSLY_USAGE_F10, APPLEKEY_POWER},
    {PRVSLY_USAGE_HOME, APPLEKEY_VOLUME_UP},
    {PRVSLY_USAGE_PAGE_UP, APPLEKEY_BRIGHTNESS_UP},
    {PRVSLY_USAGE_DELETE, APPLEKEY_POWER},
    {PRVSLY_USAGE_END, APPLEKEY_VOLUME_DOWN},
    {PRVSLY_USAGE_PAGE_DOWN, APPLEKEY_BRIGHTNESS_DOWN},
    {PRVSLY_USAGE_RIGHT, APPLEKEY_RIGHT_ARROW},
    {PRVSLY_USAGE_LEFT, APPLEKEY_LEFT_ARROW},
    {PRVSLY_USAGE_DOWN, APPLEKEY_DOWN_ARROW},
    {PRVSLY_USAGE_UP, APPLEKEY_UP_ARROW},
    {0x53, APPLEKEY_BACKQUOTE},  // Num Lock
    {0x54, APPLEKEY_KEYPAD_DIVIDE},
    {0x55, APPLEKEY_KEYPAD_MULTIPLY},
    {0x56, APPLEKEY_KEYPAD_MINUS},
    {0x57, APPLEKEY_KEYPAD_PLUS},
    {PRVSLY_USAGE_KEYPAD_ENTER, APPLEKEY_KEYPAD_ENTER},
    {0x59, APPLEKEY_KEYPAD_1}, {0x5A, APPLEKEY_KEYPAD_2}, {0x5B, APPLEKEY_KEYPAD_3}, {0x5C, APPLEKEY_KEYPAD_4},
    {0x5D, APPLEKEY_KEYPAD_5}, {0x5E, APPLEKEY_KEYPAD_6}, {0x5F, APPLEKEY_KEYPAD_7}, {0x60, APPLEKEY_KEYPAD_8},
    {0x61, APPLEKEY_KEYPAD_9}, {0x62, APPLEKEY_KEYPAD_0},
    {0x63, APPLEKEY_KEYPAD_PERIOD},
    {0x64, APPLEKEY_LESS},  // the ISO key left of Z
    {0x65, APPLEKEY_HELP},  // the Menu key
    {0x67, APPLEKEY_KEYPAD_EQUALS},
    {ModifierUsage(PRVSLY_MODIFIER_LEFT_CONTROL), APPLEKEY_CTL_LEFT},
    {ModifierUsage(PRVSLY_MODIFIER_LEFT_SHIFT), APPLEKEY_SHIFT_LEFT},
    {ModifierUsage(PRVSLY_MODIFIER_RIGHT_CONTROL), APPLEKEY_HELP},
    {ModifierUsage(PRVSLY_MODIFIER_RIGHT_SHIFT), APPLEKEY_SHIFT_LEFT},
});

/**
 * @brief A usage's key in a table.
 * @tparam Rows The table's rows.
 * @param rows The table, each usage in it once.
 * @param usage The usage, any.
 * @return Its key code, or `std::nullopt` for a usage without a row.
 */
template <std::size_t Rows>
std::optional<std::uint8_t> Find(const std::array<KeyRow, Rows> &rows, unsigned usage) {
  for (const KeyRow &row : rows) {
    if (row.usage == usage) {
      return row.code;
    }
  }
  return std::nullopt;
}

// The NeXT keyboard's modifier bits (Previous's `kms.h`), unsigned, which
// `NextModifiers()` sets.
/// Control: `NEXTKEY_MOD_META`, `0x01`, for either Control key.
constexpr unsigned kNextControl = NEXTKEY_MOD_META;
/// The left Shift: `NEXTKEY_MOD_LSHIFT`, `0x02`, also while Caps Lock is on.
constexpr unsigned kNextLeftShift = NEXTKEY_MOD_LSHIFT;
/// The right Shift: `NEXTKEY_MOD_RSHIFT`, `0x04`.
constexpr unsigned kNextRightShift = NEXTKEY_MOD_RSHIFT;
/// The left Command: `NEXTKEY_MOD_LCTRL`, `0x08`, the left Windows key, or the
/// left Alt with the swap.
constexpr unsigned kNextLeftCommand = NEXTKEY_MOD_LCTRL;
/// The right Command: `NEXTKEY_MOD_RCTRL`, `0x10`, the right Windows key, or
/// the right Alt with the swap.
constexpr unsigned kNextRightCommand = NEXTKEY_MOD_RCTRL;
/// The left Alternate: `NEXTKEY_MOD_LALT`, `0x20`, the left Alt, or the left
/// Windows key with the swap.
constexpr unsigned kNextLeftAlternate = NEXTKEY_MOD_LALT;
/// The right Alternate: `NEXTKEY_MOD_RALT`, `0x40`, the right Alt, or the
/// right Windows key with the swap.
constexpr unsigned kNextRightAlternate = NEXTKEY_MOD_RALT;

/**
 * @brief Whether either of two modifiers is held.
 * @param held The modifier byte, `0x00` to `0xFF`.
 * @param left The left one's bit, a `PRVSLY_MODIFIER_*`.
 * @param right The right one's bit, a `PRVSLY_MODIFIER_*`.
 * @return `true` if either is, `false` if neither.
 */
constexpr bool Either(unsigned held, unsigned left, unsigned right) {
  return (held & (left | right)) != 0;
}

}  // namespace

std::optional<std::uint8_t> NextKey(unsigned usage) {
  return Find(kNextRows, usage);
}

std::optional<std::uint8_t> AppleKey(unsigned usage, bool swap) {
  if (usage == ModifierUsage(PRVSLY_MODIFIER_LEFT_GUI) || usage == ModifierUsage(PRVSLY_MODIFIER_RIGHT_GUI)) {
    return swap ? APPLEKEY_OPTION_LEFT : APPLEKEY_APPLE_LEFT;
  }
  if (usage == ModifierUsage(PRVSLY_MODIFIER_LEFT_ALT) || usage == ModifierUsage(PRVSLY_MODIFIER_RIGHT_ALT)) {
    return swap ? APPLEKEY_APPLE_LEFT : APPLEKEY_OPTION_LEFT;
  }
  return Find(kAppleRows, usage);
}

std::uint8_t NextModifiers(unsigned held, bool caps_lock, bool swap) {
  unsigned bits = 0;
  if (Either(held, PRVSLY_MODIFIER_LEFT_CONTROL, PRVSLY_MODIFIER_RIGHT_CONTROL)) {
    bits |= kNextControl;
  }
  if ((held & PRVSLY_MODIFIER_LEFT_SHIFT) != 0 || caps_lock) {
    bits |= kNextLeftShift;
  }
  if ((held & PRVSLY_MODIFIER_RIGHT_SHIFT) != 0) {
    bits |= kNextRightShift;
  }
  if ((held & PRVSLY_MODIFIER_LEFT_GUI) != 0) {
    bits |= swap ? kNextLeftAlternate : kNextLeftCommand;
  }
  if ((held & PRVSLY_MODIFIER_RIGHT_GUI) != 0) {
    bits |= swap ? kNextRightAlternate : kNextRightCommand;
  }
  if ((held & PRVSLY_MODIFIER_LEFT_ALT) != 0) {
    bits |= swap ? kNextLeftCommand : kNextLeftAlternate;
  }
  if ((held & PRVSLY_MODIFIER_RIGHT_ALT) != 0) {
    bits |= swap ? kNextRightCommand : kNextRightAlternate;
  }
  return static_cast<std::uint8_t>(bits);
}

}  // namespace prvsly
