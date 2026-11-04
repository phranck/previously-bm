/**
 * @file text_line.cpp
 * @brief A line of typed parts: see `text_line.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/text/text_line.hpp"

#include <cctype>
#include <charconv>
#include <cmath>
#include <iterator>

namespace prvsly {

namespace {

constexpr int kDecimalBase = 10;  ///< Decimal: `10`.
constexpr int kHexBase = 16;      ///< Hexadecimal: `16`.
/// `24`: enough for a 64-bit number in any base from 10 up, and its sign.
/// A number's padding stops where its digits and the padding reach it.
constexpr std::size_t kNumberCharsMax = 24;
/// `1e15`: `Fixed{}` writes values below it, and larger ones as `"big"`,
/// which keeps the scaled number inside 64 bits.
constexpr double kFixedValueMax = 1e15;
/// The most decimals `Fixed{}` writes: `9`.
constexpr unsigned kFixedDecimalsMax = 9;

constexpr char kZeroDigit = '0';                 ///< Padding: `'0'`.
constexpr char kDecimalPoint = '.';              ///< Between whole and fraction: `'.'`.
constexpr char kMinus = '-';                     ///< A negative number's sign: `'-'`.
constexpr std::string_view kNotANumber = "nan";  ///< What isn't a number: `"nan"`.
constexpr std::string_view kTooBig = "big";      ///< What is too large to write: `"big"`.

/** @brief How a number is written. */
struct DigitFormat {
  int base = kDecimalBase;     ///< The base: `kDecimalBase`, the default, or `kHexBase`.
  unsigned digits = 1;         ///< At least this many digits; `1` by default.
};

/**
 * @brief A number's digits.
 * @param number Any 64-bit number.
 * @param format Its base and least digits.
 * @param buffer Where the digits go.
 * @return The digits, upper case, all of them, with leading `'0'`s up to the
 *         least digits but to no more than `kNumberCharsMax` characters in
 *         all, in @p buffer.
 */
std::string_view Digits(std::uint64_t number, const DigitFormat &format,
                        std::array<char, kNumberCharsMax> &buffer) {
  std::array<char, kNumberCharsMax> raw{};
  const std::to_chars_result result = std::to_chars(raw.begin(), raw.end(), number, format.base);
  const auto length = static_cast<std::size_t>(std::distance(raw.begin(), result.ptr));
  // The padding takes only the room the digits leave, which they always do:
  // a 64-bit number has at most 20 digits in any base from 10 up.
  const std::size_t room = buffer.size() - length;
  const std::size_t asked = format.digits > length ? format.digits - length : 0;
  const std::size_t padding = asked < room ? asked : room;
  std::size_t out = 0;
  for (std::size_t pad = 0; pad < padding; pad++) {
    buffer.at(out++) = kZeroDigit;
  }
  for (std::size_t digit = 0; digit < length; digit++) {
    buffer.at(out++) = static_cast<char>(std::toupper(static_cast<unsigned char>(raw.at(digit))));
  }
  return {buffer.data(), out};
}

}  // namespace

TextLine &TextLine::operator<<(std::string_view text) {
  for (const char character : text) {
    *this << character;
  }
  return *this;
}

TextLine &TextLine::operator<<(const char *text) {
  if (text == nullptr) {
    return *this;
  }
  return *this << std::string_view{text};
}

TextLine &TextLine::operator<<(char character) {
  if (m_nLength < kLengthMax) {
    m_Text.at(m_nLength++) = character;
    m_Text.at(m_nLength) = '\0';
  }
  return *this;
}

TextLine &TextLine::operator<<(Hex number) {
  std::array<char, kNumberCharsMax> buffer{};
  return *this << Digits(number.value, {.base = kHexBase, .digits = number.digits}, buffer);
}

TextLine &TextLine::operator<<(Fixed number) {
  if (std::isnan(number.value)) {
    return *this << kNotANumber;
  }
  if (std::fabs(number.value) >= kFixedValueMax) {
    if (number.value < 0) {
      *this << kMinus;
    }
    return *this << kTooBig;
  }
  const unsigned decimals = number.decimals < kFixedDecimalsMax ? number.decimals : kFixedDecimalsMax;
  std::uint64_t scale = 1;
  for (unsigned decimal = 0; decimal < decimals; decimal++) {
    scale *= kDecimalBase;
  }
  // Below 1e15 times at most 1e9, well inside 64 bits.
  const auto scaled = static_cast<std::uint64_t>(std::llround(std::fabs(number.value) * static_cast<double>(scale)));
  if (number.value < 0 && scaled != 0) {
    *this << kMinus;
  }
  AppendUnsigned(scaled / scale);
  if (decimals != 0) {
    std::array<char, kNumberCharsMax> buffer{};
    *this << kDecimalPoint << Digits(scaled % scale, {.base = kDecimalBase, .digits = decimals}, buffer);
  }
  return *this;
}

TextLine &TextLine::AppendUnsigned(std::uint64_t number) {
  std::array<char, kNumberCharsMax> buffer{};
  return *this << Digits(number, {}, buffer);
}

TextLine &TextLine::AppendSigned(std::int64_t number) {
  if (number < 0) {
    *this << kMinus;
    // The magnitude as unsigned, so the most negative number has one too.
    return AppendUnsigned(std::uint64_t{0} - static_cast<std::uint64_t>(number));
  }
  return AppendUnsigned(static_cast<std::uint64_t>(number));
}

std::string_view TextLine::View() const { return {m_Text.data(), m_nLength}; }

const char *TextLine::CString() const { return m_Text.data(); }

}  // namespace prvsly
