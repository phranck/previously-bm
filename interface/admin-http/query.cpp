/**
 * @file query.cpp
 * @brief How a request's query is read: see `query.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-http/query.hpp"

#include "core/memory/span_at.hpp"
#include "core/numbers/whole_number.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

namespace prvsly::http {

namespace {

constexpr char kParameterSeparator = '&';  ///< Between two parameters: `'&'`.
constexpr char kValueSeparator = '=';      ///< Between a key and its value: `'='`.
constexpr char kEscape = '%';              ///< Starts an escape: `'%'`, followed by two hex digits.
constexpr char kFormSpace = '+';           ///< What a form writes for a space: `'+'`.
constexpr char kSpace = ' ';               ///< What `kFormSpace` stands for.
constexpr std::size_t kEscapeDigits = 2;   ///< The hex digits after `kEscape`: `2`, one byte.

}  // namespace

std::optional<std::string_view> QueryValue(std::string_view query, std::string_view key) {  // NOLINT(bugprone-easily-swappable-parameters): the query, then the key looked for in it, as a reader names them
  while (!query.empty()) {
    const std::size_t end = query.find(kParameterSeparator);
    const std::string_view parameter = query.substr(0, end);
    const std::size_t equals = parameter.find(kValueSeparator);
    if (parameter.substr(0, equals) == key) {
      return equals == std::string_view::npos ? std::string_view{} : parameter.substr(equals + 1);
    }
    if (end == std::string_view::npos) {
      break;
    }
    query.remove_prefix(end + 1);
  }
  return std::nullopt;
}

namespace {

/// The characters `PercentEncoded()` writes as they are, besides letters and digits: `"_.-~/"`, as Python's `quote()` with its default `safe="/"`.
constexpr std::string_view kUnescaped = "_.-~/";

/// The digits of an escape that `PercentEncoded()` writes: upper case, as Python's `quote()` writes them.
constexpr std::string_view kEscapeHexDigits = "0123456789ABCDEF";

/// The bits of a byte's upper hex digit: `4`.
constexpr unsigned kNibbleBits = 4;

/// A byte's lower hex digit's bits.
constexpr unsigned kNibbleMask = 0x0FU;

/**
 * @brief Decodes a text's `%XX` escapes, and its `+` too where a form wrote it.
 * @param text The text.
 * @param plus_is_space `true` to read `+` as a space, as a form writes it; `false` to keep it.
 * @return The decoded bytes.
 */
std::string Decoded(std::string_view text, bool plus_is_space) {
  std::string decoded;
  decoded.reserve(text.size());
  for (std::size_t position = 0; position < text.size(); ++position) {
    const char character = At(std::span<const char>{text}, position);
    if (plus_is_space && character == kFormSpace) {
      decoded.push_back(kSpace);
      continue;
    }
    const std::string_view digits = character == kEscape ? text.substr(position + 1, kEscapeDigits) : std::string_view{};
    const std::optional<std::uint8_t> byte = digits.size() == kEscapeDigits ? WholeNumber<std::uint8_t>(digits, kHexadecimalBase) : std::nullopt;
    if (byte) {
      decoded.push_back(static_cast<char>(*byte));
      position += kEscapeDigits;
      continue;
    }
    decoded.push_back(character);
  }
  return decoded;
}

/**
 * @brief Whether a byte is an ASCII letter or digit.
 * @param byte Any byte.
 * @return `true` for `A` to `Z`, `a` to `z` and `0` to `9`.
 */
constexpr bool IsAsciiAlphanumeric(char byte) {
  return (byte >= 'A' && byte <= 'Z') || (byte >= 'a' && byte <= 'z') || (byte >= '0' && byte <= '9');
}

}  // namespace

std::string FormDecoded(std::string_view text) { return Decoded(text, true); }

std::string PercentDecoded(std::string_view text) { return Decoded(text, false); }

std::string PercentEncoded(std::string_view text) {
  std::string encoded;
  encoded.reserve(text.size());
  for (const char character : text) {
    if (IsAsciiAlphanumeric(character) || kUnescaped.find(character) != std::string_view::npos) {
      encoded.push_back(character);
      continue;
    }
    const auto byte = static_cast<unsigned char>(character);
    encoded.push_back(kEscape);
    encoded.push_back(At(std::span<const char>{kEscapeHexDigits}, byte >> kNibbleBits));
    encoded.push_back(At(std::span<const char>{kEscapeHexDigits}, byte & kNibbleMask));
  }
  return encoded;
}

std::optional<std::size_t> QueryText(std::string_view query, std::string_view key, std::span<char> out) {  // NOLINT(bugprone-easily-swappable-parameters): the query, then the key looked for in it, as a reader names them
  const std::optional<std::string_view> value = QueryValue(query, key);
  if (!value) {
    return std::nullopt;
  }
  const std::string text = FormDecoded(*value);
  if (text.size() > out.size()) {
    return std::nullopt;
  }
  std::ranges::copy(text, out.begin());
  return text.size();
}

}  // namespace prvsly::http
