/**
 * @file key_name.hpp
 * @brief A shortcut key's name in `previous.cfg`, written and read back.
 *
 * Previous keeps its shortcut keys as numbers in `previous.cfg`, as its
 * `cfgopts.c` saves and loads its settings. `Keymap_GetKeyName()` and
 * `Keymap_GetKeyFromName()` in `input_calls.cpp` hand them over here. Knows
 * nothing of Previous, so `input_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_INPUT_KEY_NAME_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_INPUT_KEY_NAME_HPP_

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace prvsly {

/// What a key's name starts with: `"0x"`. `KeyNameOf()` writes the number in
/// hexadecimal after it, and `KeyFromName()` reads a name with it as
/// hexadecimal and one without as decimal.
inline constexpr std::string_view kKeyNamePrefix = "0x";

/// The hexadecimal digits a byte takes: `2`.
inline constexpr std::size_t kHexDigitsPerByte = 2;

/// The hexadecimal digits a key number has at most: `8`, the 32 bits of an
/// `int` on every board, a negative one written as its two's complement.
inline constexpr std::size_t kKeyNameDigitsMax = sizeof(std::uint32_t) * kHexDigitsPerByte;

/// A key's name and its NUL: `11` bytes, `kKeyNamePrefix`, the most digits a
/// number has, and the NUL, so no key number is ever cut.
inline constexpr std::size_t kKeyNameBytes = kKeyNamePrefix.size() + kKeyNameDigitsMax + 1;

/// A key's name, NUL-terminated.
using KeyName = std::array<char, kKeyNameBytes>;

/**
 * @brief A key's name, as Previous saves it in `previous.cfg`.
 * @param keycode The key, any `int`.
 * @return `kKeyNamePrefix` and the number in upper-case hexadecimal, at
 *         least two digits (`0x05`) and all of them for any number, a
 *         negative one as its two's complement (`-1` is `0xFFFFFFFF`).
 */
KeyName KeyNameOf(int keycode);

/**
 * @brief A key number from its name, as Previous loads `previous.cfg`.
 * @param name The name: hexadecimal after `kKeyNamePrefix`, decimal
 *        without it. Only its leading digits count.
 * @return The number, a hexadecimal one of eight digits taken back to the
 *         `int` `KeyNameOf()` wrote it from; `0` for a name without a
 *         number, one too large, and an empty one.
 */
int KeyFromName(std::string_view name);

}  // namespace prvsly

#endif  // PRVSLY_EMULATOR_PREVIOUS_INPUT_KEY_NAME_HPP_
