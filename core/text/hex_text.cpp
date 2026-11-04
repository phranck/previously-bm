/**
 * @file hex_text.cpp
 * @brief Hexadecimal text: see `hex_text.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/text/hex_text.hpp"

#include "core/memory/span_at.hpp"

#include <array>

namespace prvsly {

namespace {

/// The digits, in the order of their values: `0123456789abcdef`.
constexpr std::string_view kDigits = "0123456789abcdef";

/// Bits in one hex digit: `4`.
constexpr unsigned kDigitBits = 4;

/// The bits of one hex digit: `0xF`.
constexpr unsigned kDigitMask = 0xF;

/**
 * @brief The value of a hex digit.
 * @param digit Any character.
 * @return `0` to `15`, or `-1` if it is no digit of `kDigits`.
 */
int ValueOf(char digit) {
  const std::size_t found = kDigits.find(digit);
  return found == std::string_view::npos ? -1 : static_cast<int>(found);
}

}  // namespace

bool WriteHex(std::span<const std::uint8_t> bytes, std::span<char> out) {
  if (out.size() != bytes.size() * kHexDigitsPerByte) {
    return false;
  }
  for (std::size_t index = 0; index < bytes.size(); ++index) {
    const unsigned byte = At(bytes, index);
    At(out, index * kHexDigitsPerByte) = At(std::span<const char>{kDigits}, (byte >> kDigitBits) & kDigitMask);
    At(out, index * kHexDigitsPerByte + 1) = At(std::span<const char>{kDigits}, byte & kDigitMask);
  }
  return true;
}

bool ReadHex(std::string_view text, std::span<std::uint8_t> out) {
  if (text.size() != out.size() * kHexDigitsPerByte) {
    return false;
  }
  for (const char digit : text) {
    if (ValueOf(digit) < 0) {
      return false;
    }
  }
  for (std::size_t index = 0; index < out.size(); ++index) {
    const int high = ValueOf(At(std::span<const char>{text}, index * kHexDigitsPerByte));
    const int low = ValueOf(At(std::span<const char>{text}, index * kHexDigitsPerByte + 1));
    At(out, index) = static_cast<std::uint8_t>((static_cast<unsigned>(high) << kDigitBits) | static_cast<unsigned>(low));
  }
  return true;
}

}  // namespace prvsly
