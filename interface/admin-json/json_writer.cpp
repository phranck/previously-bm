/**
 * @file json_writer.cpp
 * @brief The JSON writer: see `json_writer.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-json/json_writer.hpp"

#include "core/memory/span_at.hpp"
#include "core/text/hex_text.hpp"
#include "core/text/utf8.hpp"

#include <cmath>

namespace prvsly::json {

namespace {

constexpr char kQuote = '"';                      ///< Starts and ends a string.
constexpr char kBackslash = '\\';                 ///< Starts an escape.
constexpr char kLastControl = '\x1f';             ///< The last character that is escaped for being a control.
constexpr std::string_view kControlEscapeStart = "\\u00";  ///< Starts the escape of a control character that has no short one.
constexpr std::size_t kControlEscapeDigits = 2;   ///< The hex digits that follow `kControlEscapeStart`.
constexpr std::string_view kItemSeparator = ",";  ///< Between two members or elements, compact or indented.
constexpr std::string_view kKeySeparator = ":";   ///< Between a key and its value on one line.
constexpr std::string_view kIndentedKeySeparator = ": ";  ///< Between a key and its value where the writer indents, as Python writes it.
constexpr std::string_view kLineEnd = "\n";       ///< Ends a line where the writer indents.
constexpr std::string_view kIndentSpace = " ";    ///< One space of an indented line's indent.
constexpr std::uint64_t kRadix = 10;              ///< The base a decimal number is written in.

/**
 * @brief Ten to a power.
 * @param exponent From `0` to `kDecimalPlacesMax`, where the result is still far inside 64 bits.
 * @return `1` for `0`, `10` for `1`, and so on.
 */
constexpr std::uint64_t PowerOfTen(unsigned exponent) {
  std::uint64_t power = 1;
  for (unsigned step = 0; step < exponent; ++step) {
    power *= kRadix;
  }
  return power;
}

/**
 * @brief The escape of a character a string must not hold as it is.
 * @param character Any character.
 * @return The short escape for a quote, a backslash and the five named
 *         controls; an empty text for any other character.
 */
std::string_view NamedEscape(char character) {
  switch (character) {
    case kQuote:
      return "\\\"";
    case kBackslash:
      return "\\\\";
    case '\b':
      return "\\b";
    case '\f':
      return "\\f";
    case '\n':
      return "\\n";
    case '\r':
      return "\\r";
    case '\t':
      return "\\t";
    default:
      return {};
  }
}

}  // namespace

bool Writer::BeforeValue() {
  if (m_Out.Failed()) {
    return false;
  }
  if (m_nDepth == 0) {
    if (m_bRootWritten) {
      Fail();
      return false;
    }
    m_bRootWritten = true;
    return true;
  }
  Level &level = At(std::span<Level>{m_Levels}, m_nDepth - 1);
  if (level.is_object != m_bAfterKey) {
    Fail();
    return false;
  }
  if (!m_bAfterKey) {
    if (level.has_item) {
      m_Out.Append(kItemSeparator);
    }
    AppendLineAt(m_nDepth);
  }
  level.has_item = true;
  m_bAfterKey = false;
  return !m_Out.Failed();
}

void Writer::Open(bool is_object) {
  if (!BeforeValue()) {
    return;
  }
  if (m_nDepth == kWriteDepthMax) {
    Fail();
    return;
  }
  At(std::span<Level>{m_Levels}, m_nDepth) = {.is_object = is_object, .has_item = false};
  ++m_nDepth;
  m_Out.Append(is_object ? "{" : "[");
}

void Writer::Close(bool is_object) {
  if (m_Out.Failed() || m_nDepth == 0 || m_bAfterKey || At(std::span<Level>{m_Levels}, m_nDepth - 1).is_object != is_object) {
    Fail();
    return;
  }
  --m_nDepth;
  if (At(std::span<Level>{m_Levels}, m_nDepth).has_item) {
    AppendLineAt(m_nDepth);
  }
  m_Out.Append(is_object ? "}" : "]");
}

void Writer::AppendLineAt(std::size_t levels) {
  if (m_nIndent == kCompact) {
    return;
  }
  m_Out.Append(kLineEnd);
  for (std::size_t space = 0; space < levels * m_nIndent; ++space) {
    m_Out.Append(kIndentSpace);
  }
}

void Writer::BeginObject() { Open(true); }

void Writer::EndObject() { Close(true); }

void Writer::BeginArray() { Open(false); }

void Writer::EndArray() { Close(false); }

void Writer::Key(std::string_view key) {
  if (m_Out.Failed() || m_nDepth == 0 || m_bAfterKey || !At(std::span<Level>{m_Levels}, m_nDepth - 1).is_object) {
    Fail();
    return;
  }
  if (At(std::span<Level>{m_Levels}, m_nDepth - 1).has_item) {
    m_Out.Append(kItemSeparator);
  }
  AppendLineAt(m_nDepth);
  AppendQuoted(key);
  m_Out.Append(m_nIndent == kCompact ? kKeySeparator : kIndentedKeySeparator);
  m_bAfterKey = true;
}

void Writer::AppendQuoted(std::string_view text) {
  m_Out.Append("\"");
  while (!text.empty() && !m_Out.Failed()) {
    const char first = At(std::span<const char>{text}, 0);
    const std::string_view named = NamedEscape(first);
    if (!named.empty()) {
      m_Out.Append(named);
      text.remove_prefix(1);
    } else if (static_cast<unsigned char>(first) <= static_cast<unsigned char>(kLastControl)) {
      const auto control = static_cast<std::uint8_t>(first);
      std::array<char, kControlEscapeDigits> digits{};
      static_cast<void>(WriteHex({&control, 1}, digits));
      m_Out.Append(kControlEscapeStart);
      m_Out.Append({digits.data(), digits.size()});
      text.remove_prefix(1);
    } else {
      const Utf8Step step = NextCodePoint(text);
      if (IsMalformed(step)) {
        std::array<char, kUtf8BytesMax> replacement{};
        m_Out.Append({replacement.data(), EncodeUtf8(kReplacementCharacter, replacement)});
      } else {
        m_Out.Append(text.substr(0, step.bytes));
      }
      text.remove_prefix(step.bytes);
    }
  }
  m_Out.Append("\"");
}

void Writer::String(std::string_view text) {
  if (BeforeValue()) {
    AppendQuoted(text);
  }
}

void Writer::Integer(std::int64_t value) {
  if (!BeforeValue()) {
    return;
  }
  m_Out.AppendSigned(value);
}

void Writer::Decimal(double value, unsigned places) {
  if (!BeforeValue()) {
    return;
  }
  if (places > kDecimalPlacesMax || !std::isfinite(value) || std::fabs(value) > kDecimalValueMax) {
    Fail();
    return;
  }
  const std::uint64_t scale = PowerOfTen(places);
  const auto scaled = static_cast<std::uint64_t>(std::llround(std::fabs(value) * static_cast<double>(scale)));
  if (value < 0 && scaled != 0) {
    m_Out.Append("-");
  }
  m_Out.AppendUnsigned(scaled / scale);
  if (places == 0) {
    return;
  }
  m_Out.Append(".");
  const std::uint64_t fraction = scaled % scale;
  for (unsigned place = 1; place <= places; ++place) {
    const std::uint64_t digit = fraction / PowerOfTen(places - place) % kRadix;
    m_Out.AppendUnsigned(digit);
  }
}

void Writer::Bool(bool value) {
  if (BeforeValue()) {
    m_Out.Append(value ? "true" : "false");
  }
}

void Writer::Null() {
  if (BeforeValue()) {
    m_Out.Append("null");
  }
}

}  // namespace prvsly::json
