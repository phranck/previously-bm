/**
 * @file utf8.cpp
 * @brief UTF-8 text read a code point at a time: see `utf8.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/text/utf8.hpp"

#include "core/memory/span_at.hpp"

#include <array>
#include <span>

namespace prvsly {

namespace {

/** @brief What a sequence's first byte says: how many bytes it has. */
struct Lead {
  unsigned mask = 0;        ///< The bits that tell the kind of first byte.
  unsigned tag = 0;         ///< Their value for this kind.
  std::size_t bytes = 0;    ///< The sequence's bytes, `1` to `4`.
  char32_t minimum = 0;     ///< The smallest code point it may carry; below is overlong.
};

/// The four kinds of first byte: `0xxxxxxx`, `110xxxxx`, `1110xxxx` and
/// `11110xxx`, with the smallest code point each may carry.
constexpr std::array<Lead, 4> kLeads{{
    {.mask = 0x80, .tag = 0x00, .bytes = 1, .minimum = 0x0},
    {.mask = 0xE0, .tag = 0xC0, .bytes = 2, .minimum = 0x80},
    {.mask = 0xF0, .tag = 0xE0, .bytes = 3, .minimum = 0x800},
    {.mask = 0xF8, .tag = 0xF0, .bytes = 4, .minimum = 0x10000},
}};

constexpr unsigned kContinuationMask = 0xC0U;      ///< The bits that tell a continuation byte.
constexpr unsigned kContinuationTag = 0x80U;       ///< Their value: `10xxxxxx`.
constexpr unsigned kContinuationBits = 0x3FU;      ///< What a continuation byte carries.
constexpr unsigned kBitsPerContinuation = 6;       ///< How many bits that is.
constexpr char32_t kLastCodePoint = 0x10FFFF;      ///< The largest code point.
constexpr char32_t kFirstSurrogate = 0xD800;       ///< The surrogates, which UTF-8 never carries, from here
constexpr char32_t kLastSurrogate = 0xDFFF;        ///< to here.
constexpr char32_t kSingleByteLast = 0x7F;         ///< The largest code point written in one byte.
constexpr char32_t kTwoBytesLast = 0x7FF;          ///< The largest written in two.
constexpr char32_t kThreeBytesLast = 0xFFFF;       ///< The largest written in three.

/// What a malformed sequence reads as: the replacement character, one byte.
constexpr Utf8Step kMalformed{.code_point = kReplacementCharacter, .bytes = 1};

/**
 * @brief The value of a code point's top bits, to go in a first byte.
 * @param code_point The code point.
 * @param shift How many low bits go in the bytes that follow.
 * @return The bits above @p shift.
 */
constexpr unsigned HighBits(char32_t code_point, unsigned shift) { return static_cast<unsigned>(code_point >> shift); }

/**
 * @brief A continuation byte for six bits of a code point.
 * @param code_point The code point.
 * @param shift How many bits lie below the six.
 * @return `10xxxxxx`.
 */
constexpr char Continuation(char32_t code_point, unsigned shift) {
  return static_cast<char>(kContinuationTag | (HighBits(code_point, shift) & kContinuationBits));
}

}  // namespace

Utf8Step NextCodePoint(std::string_view text) {
  if (text.empty()) {
    return {};
  }
  const std::span<const char> bytes{text};
  // Unsigned throughout, as a byte's bits are read here, never its sign.
  const unsigned first = static_cast<unsigned char>(text.front());
  for (const Lead &lead : kLeads) {
    if ((first & lead.mask) != lead.tag) {
      continue;
    }
    if (bytes.size() < lead.bytes) {
      return kMalformed;
    }
    auto code_point = static_cast<char32_t>(first & ~lead.mask);
    for (std::size_t index = 1; index < lead.bytes; ++index) {
      const unsigned next = static_cast<unsigned char>(At(bytes, index));
      if ((next & kContinuationMask) != kContinuationTag) {
        return kMalformed;
      }
      code_point = static_cast<char32_t>((code_point << kBitsPerContinuation) | (next & kContinuationBits));
    }
    if (code_point < lead.minimum || code_point > kLastCodePoint ||
        (code_point >= kFirstSurrogate && code_point <= kLastSurrogate)) {
      return kMalformed;
    }
    return {.code_point = code_point, .bytes = lead.bytes};
  }
  return kMalformed;
}

std::size_t EncodeUtf8(char32_t code_point, std::span<char, kUtf8BytesMax> out) {
  if (code_point > kLastCodePoint || (code_point >= kFirstSurrogate && code_point <= kLastSurrogate)) {
    code_point = kReplacementCharacter;
  }
  const auto lead = [code_point](const Lead &kind, unsigned shift) {
    return static_cast<char>(kind.tag | HighBits(code_point, shift));
  };
  if (code_point <= kSingleByteLast) {
    At(out, 0) = static_cast<char>(code_point);
    return 1;
  }
  if (code_point <= kTwoBytesLast) {
    At(out, 0) = lead(std::get<1>(kLeads), kBitsPerContinuation);
    At(out, 1) = Continuation(code_point, 0);
    return 2;
  }
  if (code_point <= kThreeBytesLast) {
    At(out, 0) = lead(std::get<2>(kLeads), 2 * kBitsPerContinuation);
    At(out, 1) = Continuation(code_point, kBitsPerContinuation);
    At(out, 2) = Continuation(code_point, 0);
    return 3;
  }
  At(out, 0) = lead(std::get<3>(kLeads), 3 * kBitsPerContinuation);
  At(out, 1) = Continuation(code_point, 2 * kBitsPerContinuation);
  At(out, 2) = Continuation(code_point, kBitsPerContinuation);
  At(out, 3) = Continuation(code_point, 0);
  return 4;
}

std::size_t CountCodePoints(std::string_view text) {
  std::size_t count = 0;
  while (!text.empty()) {
    text.remove_prefix(NextCodePoint(text).bytes);
    ++count;
  }
  return count;
}

}  // namespace prvsly
