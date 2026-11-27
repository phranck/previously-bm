/**
 * @file plain_text.hpp
 * @brief The text of a piece of HTML as one paragraph, as the Python admin's `lookup.plain_text()` makes an item's description of archive.org's.
 *
 * archive.org keeps an item's description as HTML, written in lines parted by
 * `<br>`. The lookup fills an entry's description with its text: every tag
 * dropped, a line break and the edge of a block part words as a space does,
 * the character references the descriptions use resolved, and every run of
 * white space one space.
 *
 * Python reads the markup with `html.parser.HTMLParser`, which knows all of
 * HTML5's named references and the rules of `<script>` and `<style>`. This
 * reads what a description holds: a tag is `<` before a letter, `/`, `!` or
 * `?` up to the `>` outside quotes, a comment runs to `-->`, a numeric
 * reference and `&amp;`, `&lt;`, `&gt;`, `&quot;`, `&apos;` and `&nbsp;` are
 * resolved, and any other `&` stays as it is. A numeric reference to a
 * control from U+0080 to U+009F stands for nothing here, where Python reads
 * it as the Windows-1252 character of that byte. Pure, so
 * `plain_text_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_SOFTWARE_PLAIN_TEXT_HPP_
#define PRVSLY_INTERFACE_ADMIN_SOFTWARE_PLAIN_TEXT_HPP_

#include <cstddef>
#include <string>
#include <string_view>

namespace prvsly::admin {

/// What closes a text that was cut: `"…"`, U+2026, as Python's `plain_text()` closes it.
inline constexpr std::string_view kCutMark = "\xE2\x80\xA6";

/**
 * @brief Whether a code point is white space as Python's `str.split()` without a separator takes it.
 * @param code_point Any code point.
 * @return `true` for U+0009 to U+000D, U+001C to U+0020, U+0085, U+00A0, U+1680, U+2000 to U+200A, U+2028, U+2029, U+202F, U+205F and U+3000.
 */
[[nodiscard]] bool IsPythonSpace(char32_t code_point);

/**
 * @brief A text with every run of white space one space, none at either end, as Python's `" ".join(text.split())`.
 * @param text UTF-8; a malformed byte is kept as it is and counts as no white space.
 * @return The text.
 */
[[nodiscard]] std::string CollapsedSpaces(std::string_view text);

/**
 * @brief A text cut to a number of code points, as Python's `text[:longest]`.
 * @param text UTF-8; a malformed byte counts as one code point.
 * @param longest The most code points kept, `0` or more.
 * @return The first @p longest code points, or the whole text where it has no more.
 */
[[nodiscard]] std::string_view FirstCodePoints(std::string_view text, std::size_t longest);

/**
 * @brief The text of a piece of HTML as one paragraph, as Python's `plain_text()`.
 * @param markup HTML as archive.org keeps a description, UTF-8.
 * @param longest The most code points the text may have, at least `1`: `kDescriptionCodePointsMax` for a description.
 * @return The text with every run of white space one space. A text longer than @p longest is cut to its first `longest - 1` code points, then before the last space in them where there is one, and closed with `kCutMark`.
 */
[[nodiscard]] std::string PlainText(std::string_view markup, std::size_t longest);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_SOFTWARE_PLAIN_TEXT_HPP_
