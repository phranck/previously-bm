/**
 * @file base64.cpp
 * @brief Base64: see `base64.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/text/base64.hpp"

#include "core/memory/span_at.hpp"

#include <algorithm>
#include <string_view>

namespace prvsly {

namespace {

/// The 64 characters, each standing for six bits: RFC 4648's standard alphabet.
constexpr std::string_view kAlphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

/// What fills a group whose bytes ran out: `'='`.
constexpr char kPadding = '=';

/// The bits each character stands for: `6`.
constexpr unsigned kCharacterBits = 6;

/// The bits of one byte: `8`.
constexpr unsigned kByteBits = 8;

/// The six bits of one character, at the bottom of a word.
constexpr std::uint32_t kCharacterMask = 0x3FU;

}  // namespace

std::string Base64Encoded(std::span<const std::uint8_t> bytes) {
  std::string text;
  text.reserve(Base64Length(bytes.size()));
  for (std::size_t start = 0; start < bytes.size(); start += kBase64GroupBytes) {
    const std::size_t taken = std::min(kBase64GroupBytes, bytes.size() - start);
    std::uint32_t group = 0;
    for (std::size_t index = 0; index < kBase64GroupBytes; ++index) {
      group = (group << kByteBits) | (index < taken ? At(bytes, start + index) : 0U);
    }
    // A group of `taken` bytes writes `taken + 1` characters before its padding.
    for (std::size_t index = 0; index < kBase64GroupCharacters; ++index) {
      const unsigned shift = kCharacterBits * static_cast<unsigned>(kBase64GroupCharacters - 1 - index);
      text.push_back(index <= taken ? At(std::span<const char>{kAlphabet}, (group >> shift) & kCharacterMask) : kPadding);
    }
  }
  return text;
}

}  // namespace prvsly
