/**
 * @file plain_text.cpp
 * @brief The text of a piece of HTML: see `plain_text.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-software/plain_text.hpp"

#include "core/memory/span_at.hpp"
#include "core/numbers/whole_number.hpp"
#include "core/text/any_case.hpp"
#include "core/text/utf8.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace prvsly::admin {

namespace {

constexpr char kTagOpen = '<';                      ///< Starts a tag, where a letter, `/`, `!` or `?` follows.
constexpr char kTagClose = '>';                     ///< Ends a tag.
constexpr char kEndTagMark = '/';                   ///< Starts an end tag's name, and ends an empty tag.
constexpr char kDeclarationMark = '!';              ///< Starts a declaration or a comment.
constexpr char kInstructionMark = '?';              ///< Starts a processing instruction.
constexpr char kDoubleQuote = '"';                  ///< Quotes an attribute's value.
constexpr char kSingleQuote = '\'';                 ///< Quotes an attribute's value too.
constexpr char kReferenceOpen = '&';                ///< Starts a character reference.
constexpr char kReferenceClose = ';';               ///< Ends a character reference.
constexpr char kNumericMark = '#';                  ///< After `&`: the reference is a number.
constexpr char kSpace = ' ';                        ///< What a parting tag adds, and what joins words.
constexpr std::string_view kCommentOpen = "<!--";   ///< Starts a comment.
constexpr std::string_view kCommentClose = "-->";   ///< Ends a comment.
constexpr std::string_view kHexMarks = "xX";        ///< After `&#`: the number is hexadecimal.
constexpr std::string_view kTagNameEnds = " \t\n\r\f/>";  ///< What ends a tag's name.

/// The tags that part words where they start and end, as Python's `_Text.PARTING`.
constexpr std::array<std::string_view, 12> kPartingTags{"br", "p", "div", "li", "tr", "td", "h1", "h2", "h3", "h4", "h5", "h6"};

/** @brief A named character reference this resolves. */
struct NamedReference {
  std::string_view name{};        ///< Its name between `&` and `;`; empty by default.
  std::string_view text{};        ///< What it stands for, UTF-8; empty by default.
  bool needs_close = true;        ///< Whether it stands for anything only with its `;`, as HTML5 has it for every name but the legacy ones; `true` by default.
};

/// The named references a description uses, as HTML5 names them.
constexpr std::array<NamedReference, 6> kNamedReferences{{
    {.name = "amp", .text = "&", .needs_close = false},
    {.name = "lt", .text = "<", .needs_close = false},
    {.name = "gt", .text = ">", .needs_close = false},
    {.name = "quot", .text = "\"", .needs_close = false},
    {.name = "apos", .text = "'", .needs_close = true},
    {.name = "nbsp", .text = "\xC2\xA0", .needs_close = false},
}};

/// The last C0 control a numeric reference drops, as Python's `html.unescape()` drops it: U+001F.
constexpr char32_t kLastC0Control = 0x1F;
/// The first C1 control a numeric reference drops: U+007F, DELETE.
constexpr char32_t kFirstC1Control = 0x7F;
/// The last C1 control a numeric reference drops: U+009F.
constexpr char32_t kLastC1Control = 0x9F;
/// The C0 controls a numeric reference keeps as they are: tab, line feed, form feed and carriage return, which collapse into spaces.
constexpr std::array<char32_t, 4> kKeptControls{U'\t', U'\n', U'\f', U'\r'};

/// The ranges of `IsPythonSpace()`: first and last code point of each.
constexpr std::array<std::array<char32_t, 2>, 10> kPythonSpaces{{
    {0x0009, 0x000D},
    {0x001C, 0x0020},
    {0x0085, 0x0085},
    {0x00A0, 0x00A0},
    {0x1680, 0x1680},
    {0x2000, 0x200A},
    {0x2028, 0x2029},
    {0x202F, 0x202F},
    {0x205F, 0x205F},
    {0x3000, 0x3000},
}};

/**
 * @brief Whether a byte is an ASCII letter.
 * @param byte Any byte.
 * @return `true` for `A` to `Z` and `a` to `z`.
 */
constexpr bool IsAsciiLetter(char byte) { return (byte >= 'A' && byte <= 'Z') || (byte >= 'a' && byte <= 'z'); }

/**
 * @brief Appends a code point as UTF-8.
 * @param text Where it goes.
 * @param code_point Any code point; one UTF-8 cannot hold is written as U+FFFD.
 */
void AppendCodePoint(std::string &text, char32_t code_point) {
  std::array<char, kUtf8BytesMax> bytes{};
  const std::size_t count = EncodeUtf8(code_point, bytes);
  text.append(bytes.data(), count);
}

/**
 * @brief Where a tag ends, its quoted values skipped.
 * @param markup The markup.
 * @param from The place after the tag's `<`.
 * @return The place of its `>`; `std::string_view::npos` where none follows.
 */
std::size_t TagEnd(std::string_view markup, std::size_t from) {
  char quote = 0;
  for (std::size_t position = from; position < markup.size(); ++position) {
    const char character = At(std::span<const char>{markup}, position);
    if (quote != 0) {
      quote = character == quote ? 0 : quote;
    } else if (character == kDoubleQuote || character == kSingleQuote) {
      quote = character;
    } else if (character == kTagClose) {
      return position;
    }
  }
  return std::string_view::npos;
}

/**
 * @brief Whether a tag parts words.
 * @param inside What stands between the tag's `<` and `>`.
 * @return `true` for a start, end or empty tag whose name is one of `kPartingTags`, in any case.
 */
bool PartsWords(std::string_view inside) {
  if (inside.starts_with(kEndTagMark)) {
    inside.remove_prefix(1);
  }
  const std::string_view name = inside.substr(0, inside.find_first_of(kTagNameEnds));
  return std::ranges::any_of(kPartingTags, [name](std::string_view tag) { return EqualAnyCase(name, tag); });
}

/** @brief A character reference read. */
struct Reference {
  std::string text{};     ///< What it stands for, UTF-8; empty for a reference that stands for nothing. Empty by default.
  std::size_t bytes = 0;  ///< How many bytes of the markup it took, from its `&` on; `0` by default, where no reference stands there.
};

/**
 * @brief What a numeric reference stands for, as Python's `html.unescape()` resolves it.
 * @param code_point The number it names.
 * @return U+FFFD for `0`, a surrogate and a number past U+10FFFF; nothing for a control but `kKeptControls`; the code point for anything else.
 */
std::string NumericText(char32_t code_point) {
  std::string text;
  const bool control = (code_point <= kLastC0Control || (code_point >= kFirstC1Control && code_point <= kLastC1Control)) &&
                       std::ranges::find(kKeptControls, code_point) == kKeptControls.end();
  if (code_point == 0 || !IsScalarValue(code_point)) {
    AppendCodePoint(text, kReplacementCharacter);
  } else if (!control) {
    AppendCodePoint(text, code_point);
  }
  return text;
}

/**
 * @brief Reads a character reference.
 * @param rest The markup from an `&` on.
 * @return What it stands for and its bytes; `0` bytes where the `&` starts no reference this resolves.
 */
Reference ReadReference(std::string_view rest) {
  const std::string_view after = rest.substr(1);
  if (after.starts_with(kNumericMark)) {
    const bool hex = after.size() > 1 && kHexMarks.find(At(std::span<const char>{after}, 1)) != std::string_view::npos;
    const std::size_t first = hex ? 2 : 1;
    const std::string_view digits_allowed = hex ? "0123456789abcdefABCDEF" : "0123456789";
    const std::size_t last = after.find_first_not_of(digits_allowed, first);
    const std::string_view digits = after.substr(first, last == std::string_view::npos ? std::string_view::npos : last - first);
    if (digits.empty()) {
      return {};
    }
    const std::optional<std::uint32_t> number = WholeNumber<std::uint32_t>(digits, hex ? kHexadecimalBase : kDecimalBase);
    std::size_t bytes = 1 + first + digits.size();
    if (bytes < rest.size() && At(std::span<const char>{rest}, bytes) == kReferenceClose) {
      ++bytes;
    }
    return {.text = NumericText(number ? static_cast<char32_t>(*number) : kLastCodePoint + 1), .bytes = bytes};
  }
  for (const NamedReference &named : kNamedReferences) {
    if (!after.starts_with(named.name)) {
      continue;
    }
    const bool closed = after.substr(named.name.size()).starts_with(kReferenceClose);
    if (closed || !named.needs_close) {
      return {.text = std::string{named.text}, .bytes = 1 + named.name.size() + (closed ? 1 : 0)};
    }
  }
  return {};
}

/**
 * @brief The text of a piece of HTML before its white space is collapsed, as Python's `_Text` collects it.
 * @param markup The markup.
 * @return Its data, a space for each parting tag, its references resolved.
 */
std::string MarkupText(std::string_view markup) {
  std::string text;
  text.reserve(markup.size());
  std::size_t position = 0;
  while (position < markup.size()) {
    const std::string_view rest = markup.substr(position);
    const char character = At(std::span<const char>{rest}, 0);
    if (character == kTagOpen && rest.starts_with(kCommentOpen)) {
      const std::size_t close = rest.find(kCommentClose, kCommentOpen.size());
      position = close == std::string_view::npos ? markup.size() : position + close + kCommentClose.size();
      continue;
    }
    const char next = rest.size() > 1 ? At(std::span<const char>{rest}, 1) : '\0';
    if (character == kTagOpen && (IsAsciiLetter(next) || next == kEndTagMark || next == kDeclarationMark || next == kInstructionMark)) {
      const std::size_t close = TagEnd(rest, 1);
      if (close != std::string_view::npos) {
        if (next != kDeclarationMark && next != kInstructionMark && PartsWords(rest.substr(1, close - 1))) {
          text.push_back(kSpace);
        }
        position += close + 1;
        continue;
      }
    }
    if (character == kReferenceOpen) {
      const Reference reference = ReadReference(rest);
      if (reference.bytes != 0) {
        text.append(reference.text);
        position += reference.bytes;
        continue;
      }
    }
    text.push_back(character);
    ++position;
  }
  return text;
}

}  // namespace

bool IsPythonSpace(char32_t code_point) {
  return std::ranges::any_of(kPythonSpaces, [code_point](const std::array<char32_t, 2> &range) {
    return code_point >= range.front() && code_point <= range.back();
  });
}

std::string CollapsedSpaces(std::string_view text) {
  std::string collapsed;
  collapsed.reserve(text.size());
  bool spaced = false;
  std::size_t position = 0;
  while (position < text.size()) {
    const Utf8Step step = NextCodePoint(text.substr(position));
    if (!IsMalformed(step) && IsPythonSpace(step.code_point)) {
      spaced = true;
    } else {
      if (spaced && !collapsed.empty()) {
        collapsed.push_back(kSpace);
      }
      spaced = false;
      collapsed.append(text.substr(position, step.bytes));
    }
    position += step.bytes;
  }
  return collapsed;
}

std::string_view FirstCodePoints(std::string_view text, std::size_t longest) {
  std::size_t position = 0;
  for (std::size_t counted = 0; counted < longest && position < text.size(); ++counted) {
    position += NextCodePoint(text.substr(position)).bytes;
  }
  return text.substr(0, position);
}

std::string PlainText(std::string_view markup, std::size_t longest) {
  std::string text = CollapsedSpaces(MarkupText(markup));
  if (CountCodePoints(text) <= longest) {
    return text;
  }
  std::string_view kept = FirstCodePoints(text, longest - 1);
  const std::size_t last_space = kept.rfind(kSpace);
  if (last_space != std::string_view::npos) {
    kept = kept.substr(0, last_space);
  }
  return std::string{kept} + std::string{kCutMark};
}

}  // namespace prvsly::admin
