/**
 * @file us_layout.cpp
 * @brief The US keyboard's layout: see `us_layout.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/input/us_layout.hpp"

#include "core/input/usages.h"

#include <array>
#include <cstddef>
#include <string_view>

namespace prvsly::input {

namespace {

/// The usage of `'a'`: `0x04`; the letters follow in order up to `'z'` at
/// `0x1D`. A lower case letter is its key alone and a capital the same key
/// with Shift.
constexpr std::uint8_t kUsageA = 0x04;
/// The letters' keys: `26`, from `kUsageA` on.
constexpr unsigned kLetters = 26;
/// The usage of `'1'`: `0x1E`; the digits to `'9'` follow, then `'0'` at
/// `0x27`. A character's place in `kDigits` or `kShiftedDigits` is its key's
/// distance from it.
constexpr std::uint8_t kUsageOne = 0x1E;
/// The digits' row, in the order of their keys: `"1234567890"`.
constexpr std::string_view kDigits = "1234567890";
/// The same keys with Shift: `"!@#$%^&*()"`, as a US keyboard has them.
constexpr std::string_view kShiftedDigits = "!@#$%^&*()";

/** @brief A symbol key: the character without Shift, with it, and its usage. */
struct SymbolKey {
  char plain = 0;          ///< Without Shift, as `'-'` on the minus key; none by default.
  char shifted = 0;        ///< With Shift, as `'_'` on the minus key; none by default.
  std::uint8_t usage = 0;  ///< Its USB HID usage, `0x2D` to `0x38`; no key by default.
};

/// The US keyboard's `11` symbol keys outside the digits' row, from minus at
/// `0x2D` to slash at `0x38`.
constexpr std::array<SymbolKey, 11> kSymbols{{
    {.plain = '-', .shifted = '_', .usage = 0x2D},
    {.plain = '=', .shifted = '+', .usage = 0x2E},
    {.plain = '[', .shifted = '{', .usage = 0x2F},
    {.plain = ']', .shifted = '}', .usage = 0x30},
    {.plain = '\\', .shifted = '|', .usage = 0x31},
    {.plain = ';', .shifted = ':', .usage = 0x33},
    {.plain = '\'', .shifted = '"', .usage = 0x34},
    {.plain = '`', .shifted = '~', .usage = 0x35},
    {.plain = ',', .shifted = '<', .usage = 0x36},
    {.plain = '.', .shifted = '>', .usage = 0x37},
    {.plain = '/', .shifted = '?', .usage = 0x38},
}};

}  // namespace

std::optional<TypedKey> UsKey(char character) {
  if (character >= 'a' && character <= 'z') {
    return TypedKey{.usage = static_cast<std::uint8_t>(kUsageA + (character - 'a'))};
  }
  if (character >= 'A' && character <= 'Z') {
    return TypedKey{.usage = static_cast<std::uint8_t>(kUsageA + (character - 'A')), .shift = true};
  }
  if (character == ' ') {
    return TypedKey{.usage = PRVSLY_USAGE_SPACE};
  }
  if (character == '\n') {
    return TypedKey{.usage = PRVSLY_USAGE_RETURN};
  }
  if (const std::size_t digit = kDigits.find(character); digit != std::string_view::npos) {
    return TypedKey{.usage = static_cast<std::uint8_t>(kUsageOne + digit)};
  }
  if (const std::size_t digit = kShiftedDigits.find(character); digit != std::string_view::npos) {
    return TypedKey{.usage = static_cast<std::uint8_t>(kUsageOne + digit), .shift = true};
  }
  for (const SymbolKey &symbol : kSymbols) {
    if (character == symbol.plain || character == symbol.shifted) {
      return TypedKey{.usage = symbol.usage, .shift = character == symbol.shifted};
    }
  }
  return std::nullopt;
}

std::optional<char> UsCharacter(unsigned usage, bool shift) {
  if (usage >= kUsageA && usage < kUsageA + kLetters) {
    return static_cast<char>((shift ? 'A' : 'a') + (usage - kUsageA));
  }
  if (usage == PRVSLY_USAGE_SPACE) {
    return ' ';
  }
  if (usage >= kUsageOne && usage < kUsageOne + kDigits.size()) {
    return (shift ? kShiftedDigits : kDigits).at(usage - kUsageOne);
  }
  for (const SymbolKey &symbol : kSymbols) {
    if (usage == symbol.usage) {
      return shift ? symbol.shifted : symbol.plain;
    }
  }
  return std::nullopt;
}

}  // namespace prvsly::input
