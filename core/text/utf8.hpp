/**
 * @file utf8.hpp
 * @brief UTF-8 text read a code point at a time.
 *
 * The menu's words are UTF-8, and its text is drawn a glyph a code point
 * (`interface/nextstep/text.hpp`). A sequence that isn't UTF-8 reads as
 * `kReplacementCharacter` and takes one byte, so the rest of the text still
 * reads, as a browser shows such text (WHATWG Encoding, "UTF-8 decoder").
 * Pure, so `utf8_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_TEXT_UTF8_HPP_
#define PRVSLY_CORE_TEXT_UTF8_HPP_

#include <cstddef>
#include <span>
#include <string_view>

namespace prvsly {

/// What a malformed sequence reads as: U+FFFD, the replacement character.
inline constexpr char32_t kReplacementCharacter = U'\uFFFD';

/// The most bytes one code point takes in UTF-8: `4`.
inline constexpr std::size_t kUtf8BytesMax = 4;

/// The largest code point Unicode has: U+10FFFF.
inline constexpr char32_t kLastCodePoint = 0x10FFFF;
/// The first of the surrogates, which stand for no character on their own and
/// which UTF-8 never holds: U+D800.
inline constexpr char32_t kFirstSurrogate = 0xD800;
/// The last of them: U+DFFF.
inline constexpr char32_t kLastSurrogate = 0xDFFF;

/// The two bits of a byte that tell a continuation byte: `0xC0`.
inline constexpr unsigned kContinuationMask = 0xC0U;
/// Their value in a continuation byte, `10xxxxxx`: `0x80`.
inline constexpr unsigned kContinuationTag = 0x80U;

/**
 * @brief Whether a code point is one UTF-8 can hold: a Unicode scalar value.
 * @param code_point Any value.
 * @return `true` from U+0000 to `kLastCodePoint` without the surrogates from
 *         `kFirstSurrogate` to `kLastSurrogate`; `false` for a surrogate and
 *         for every value past `kLastCodePoint`.
 */
[[nodiscard]] constexpr bool IsScalarValue(char32_t code_point) {
  return code_point <= kLastCodePoint && (code_point < kFirstSurrogate || code_point > kLastSurrogate);
}

/**
 * @brief Whether a byte continues a code point rather than beginning one.
 *
 * A text's characters begin at every byte but these, so counting the others
 * counts a well-formed text's code points, and stepping back over them finds
 * the first byte of the last one.
 *
 * @param byte Any byte of UTF-8.
 * @return `true` for `10xxxxxx` (`kContinuationTag` under
 *         `kContinuationMask`); `false` for every other byte.
 */
[[nodiscard]] constexpr bool IsContinuationByte(char byte) {
  return (static_cast<unsigned>(static_cast<unsigned char>(byte)) & kContinuationMask) == kContinuationTag;
}

/** @brief One code point read, and the bytes it took. */
struct Utf8Step {
  /// The code point, from U+0000 to U+10FFFF without the surrogates, or
  /// `kReplacementCharacter` for a malformed sequence; U+0000 by default.
  char32_t code_point = 0;
  /// The bytes it took: `1` to `4`, `1` for a malformed sequence, and `0`,
  /// the default, for an empty text.
  std::size_t bytes = 0;
};

/**
 * @brief Reads the code point a text starts with.
 * @param text UTF-8, any bytes.
 * @return The code point and its bytes; an empty text gives `0` bytes.
 */
[[nodiscard]] Utf8Step NextCodePoint(std::string_view text);

/**
 * @brief Whether a step read a malformed sequence.
 *
 * A malformed sequence reads as `kReplacementCharacter` in one byte, and a
 * well-formed U+FFFD takes three, so the pair tells them apart.
 *
 * @param step What `NextCodePoint()` returned.
 * @return `true` for a malformed sequence; `false` for a code point and for
 *         the empty text's `0` bytes.
 */
[[nodiscard]] constexpr bool IsMalformed(const Utf8Step &step) {
  return step.code_point == kReplacementCharacter && step.bytes == 1;
}

/**
 * @brief Writes a code point as UTF-8.
 * @param code_point Any value; a surrogate or one past U+10FFFF, which UTF-8
 *        cannot hold, is written as `kReplacementCharacter`.
 * @param out Where the bytes go, no terminating NUL.
 * @return The bytes written, `1` to `kUtf8BytesMax`.
 */
std::size_t EncodeUtf8(char32_t code_point, std::span<char, kUtf8BytesMax> out);

/**
 * @brief How many code points a text holds, as `NextCodePoint()` reads it.
 * @param text UTF-8, any bytes; each malformed byte counts as one.
 * @return The count, `0` for an empty text.
 */
[[nodiscard]] std::size_t CountCodePoints(std::string_view text);

}  // namespace prvsly

#endif  // PRVSLY_CORE_TEXT_UTF8_HPP_
