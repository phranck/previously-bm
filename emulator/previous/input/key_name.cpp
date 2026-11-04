/**
 * @file key_name.cpp
 * @brief A shortcut key's name in `previous.cfg`: see `key_name.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/input/key_name.hpp"

#include "core/text/copy_text.hpp"
#include "core/text/text_line.hpp"

#include <bit>
#include <charconv>
#include <memory>
#include <system_error>

namespace prvsly {

namespace {

constexpr int kHexBase = 16;          ///< The base of a name with `kKeyNamePrefix`: `16`.
constexpr int kDecimalBase = 10;      ///< The base of one without: `10`.
constexpr unsigned kNameDigitsMin = 2;  ///< The digits a name has at least: `2`, so key `0x5` is `"0x05"`.

/**
 * @brief Leading digits as a number of some type.
 * @param digits The text, its leading digits counted.
 * @param base `kHexBase` or `kDecimalBase`.
 * @return The number, or `0` without one or for one too large.
 */
template <typename Number>
Number LeadingNumber(std::string_view digits, int base) {
  const char *const first = std::to_address(digits.begin());
  const char *const last = std::to_address(digits.end());
  Number number = 0;
  const std::from_chars_result read = std::from_chars(first, last, number, base);
  return read.ec == std::errc{} ? number : 0;
}

}  // namespace

KeyName KeyNameOf(int keycode) {
  TextLine line;
  line << kKeyNamePrefix << Hex{.value = std::bit_cast<std::uint32_t>(keycode), .digits = kNameDigitsMin};
  KeyName name{};
  CopyText(line.View(), name);
  return name;
}

int KeyFromName(std::string_view name) {
  if (name.starts_with(kKeyNamePrefix)) {
    // As the unsigned 32 bits KeyNameOf() wrote, so a negative key comes back.
    return std::bit_cast<int>(LeadingNumber<std::uint32_t>(name.substr(kKeyNamePrefix.size()), kHexBase));
  }
  return LeadingNumber<int>(name, kDecimalBase);
}

}  // namespace prvsly
