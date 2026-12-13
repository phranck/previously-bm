/**
 * @file yaml_line.cpp
 * @brief Reads the YAML Raspberry Pi Imager writes a line at a time: see
 *        `yaml_line.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/text/yaml_line.hpp"

#include "core/memory/span_at.hpp"
#include "core/text/trim.hpp"
#include "core/text/utf8.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>

namespace prvsly {

namespace {

/// What ends a line: `'\n'`.
constexpr char kLineEnd = '\n';
/// What a double-quoted value stands between: `'"'`.
constexpr char kQuote = '"';
/// What starts an escape in it: `'\\'`.
constexpr char kEscape = '\\';
/// The digits of a `\x` escape: `2`.
constexpr std::size_t kByteDigits = 2;
/// The digits of a `\u` escape: `4`.
constexpr std::size_t kCodePointDigits = 4;
/// The base of an escape's digits: `16`.
constexpr unsigned kHexBase = 16;
/// The value of the hexadecimal digit `a` or `A`: `10`.
constexpr unsigned kHexLetterValue = 10;

/**
 * @brief One hexadecimal digit's value.
 * @param digit Any character.
 * @return `0` to `15`; none for a character that is no hexadecimal digit.
 */
std::optional<unsigned> HexDigit(char digit) {
  if (digit >= '0' && digit <= '9') {
    return static_cast<unsigned>(digit - '0');
  }
  if (digit >= 'a' && digit <= 'f') {
    return static_cast<unsigned>(digit - 'a') + kHexLetterValue;
  }
  if (digit >= 'A' && digit <= 'F') {
    return static_cast<unsigned>(digit - 'A') + kHexLetterValue;
  }
  return std::nullopt;
}

/**
 * @brief The number some hexadecimal digits write.
 * @param digits The digits.
 * @return Their value; none where one is no hexadecimal digit.
 */
std::optional<char32_t> HexNumber(std::string_view digits) {
  char32_t value = 0;
  for (const char digit : digits) {
    const std::optional<unsigned> half = HexDigit(digit);
    if (!half) {
      return std::nullopt;
    }
    value = value * kHexBase + *half;
  }
  return value;
}

/** @brief Bytes written one after another into a buffer, failing for good where one does not fit. */
class Bytes {
public:
  /**
   * @brief Bytes into a buffer.
   * @param out The buffer.
   */
  explicit Bytes(std::span<char> out) : m_Out(out) {}

  /**
   * @brief Appends bytes.
   * @param bytes Any.
   */
  void Add(std::string_view bytes) {
    if (m_bFailed || bytes.size() > m_Out.size() - m_nSize) {
      m_bFailed = true;
      return;
    }
    std::ranges::copy(bytes, m_Out.begin() + static_cast<std::ptrdiff_t>(m_nSize));
    m_nSize += bytes.size();
  }

  /** @brief Fails for good. */
  void Fail() { m_bFailed = true; }

  /**
   * @brief How many bytes were written.
   * @return The count; none where one did not fit or the writing failed.
   */
  [[nodiscard]] std::optional<std::size_t> Size() const { return m_bFailed ? std::nullopt : std::optional{m_nSize}; }

private:
  std::span<char> m_Out;    ///< The buffer.
  std::size_t m_nSize = 0;  ///< The bytes written; `0` at the start.
  bool m_bFailed = false;   ///< Whether one did not fit; `false` at the start.
};

/**
 * @brief Adds what one escape of a double-quoted value stands for.
 * @param rest The value from the character after the backslash.
 * @param bytes Where it goes.
 * @return The characters the escape took after the backslash; `0` for an
 *         escape YAML does not have, which fails @p bytes.
 */
std::size_t AddEscape(std::string_view rest, Bytes &bytes) {
  if (rest.empty()) {
    bytes.Fail();
    return 0;
  }
  const char kind = rest.front();
  const std::size_t digits = kind == 'x' ? kByteDigits : kind == 'u' ? kCodePointDigits : 0;
  if (digits != 0) {
    const std::optional<char32_t> value = rest.size() > digits ? HexNumber(rest.substr(1, digits)) : std::nullopt;
    if (!value) {
      bytes.Fail();
      return 0;
    }
    if (kind == 'x') {
      // The Imager writes a name that is not UTF-8 one byte at a time.
      const char byte = static_cast<char>(*value);
      bytes.Add({&byte, 1});
    } else {
      std::array<char, kUtf8BytesMax> encoded{};
      bytes.Add({encoded.data(), EncodeUtf8(*value, encoded)});
    }
    return 1 + digits;
  }
  char plain = '\0';
  switch (kind) {
    case '\\':
    case '"':
    case '/':
      plain = kind;
      break;
    case 'n':
      plain = '\n';
      break;
    case 'r':
      plain = '\r';
      break;
    case 't':
      plain = '\t';
      break;
    case 'b':
      plain = '\b';
      break;
    case 'f':
      plain = '\f';
      break;
    case '0':
      break;
    default:
      bytes.Fail();
      return 0;
  }
  bytes.Add({&plain, 1});
  return 1;
}

}  // namespace

std::optional<std::size_t> ReadYamlValue(std::string_view text, std::span<char> out) {
  Bytes bytes(out);
  if (text.empty() || text.front() != kQuote) {
    bytes.Add(TrimmedText(text, kYamlBlanks));
    return bytes.Size();
  }
  const std::span<const char> characters{text};
  std::size_t at = 1;
  while (at < text.size() && At(characters, at) != kQuote) {
    if (At(characters, at) == kEscape) {
      const std::size_t taken = AddEscape(text.substr(at + 1), bytes);
      if (taken == 0) {
        return std::nullopt;
      }
      at += 1 + taken;
    } else {
      bytes.Add(text.substr(at, 1));
      ++at;
    }
  }
  return at < text.size() ? bytes.Size() : std::nullopt;
}

YamlLine TakeYamlLine(std::string_view &rest) {
  const std::size_t end = rest.find(kLineEnd);
  const std::string_view raw = rest.substr(0, end);
  rest = end == std::string_view::npos ? std::string_view{} : rest.substr(end + 1);
  const std::size_t first = raw.find_first_not_of(kYamlBlanks);
  return {.indent = first == std::string_view::npos ? raw.size() : first, .text = TrimmedText(raw, kYamlBlanks)};
}

bool StartsWithYamlKey(std::string_view line, std::string_view key) {
  if (!line.starts_with(key)) {
    return false;
  }
  const std::string_view after = line.substr(key.size());
  return after.empty() || kYamlBlanks.find(after.front()) != std::string_view::npos;
}

std::string_view YamlValueAfter(std::string_view line, std::string_view key) {
  return TrimmedText(line.substr(key.size()), kYamlBlanks);
}

}  // namespace prvsly
