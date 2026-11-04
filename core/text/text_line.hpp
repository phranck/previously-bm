/**
 * @file text_line.hpp
 * @brief A line of text put together from typed parts.
 *
 * For log lines and other short texts:
 *
 *     line << "HDMI" << port << ", " << Fixed{hz, 2} << " Hz";
 *
 * Every part is written by its type, so a part can never be read as
 * another type the way a printf format can mistake it (C++ Core
 * Guidelines, ES.34 and Type.8). Every log line is one (`LogLine` in
 * `boards/raspberry-pi/log/log.hpp`). Pure computation, so
 * `core/text/text_line_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_TEXT_TEXT_LINE_HPP_
#define PRVSLY_CORE_TEXT_TEXT_LINE_HPP_

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace prvsly {

/** @brief A number written in hexadecimal. */
struct Hex {
  /// The number, any 64-bit value; `0` by default.
  std::uint64_t value = 0;
  /// At least this many digits, upper case, with leading `0`s; `1` by
  /// default. A number with more digits keeps them all, and so does a
  /// number padded wider: the padding stops where the digits and it reach
  /// `24` characters.
  unsigned digits = 1;
};

/** @brief A number written with a fixed number of decimals. */
struct Fixed {
  /// The number, rounded half away from zero; `0.0` by default. A NaN is
  /// written `"nan"`, and from 1e15 on `"big"` or `"-big"`.
  double value = 0.0;
  /// The digits after the point, `0` to `9`; more are written as `9`. `0`,
  /// the default, writes no point.
  unsigned decimals = 0;
};

/** @brief A line of text, at most `kLengthMax` characters. */
class TextLine {
public:
  /// The most characters a line holds: `255`; whatever goes past it is left
  /// out, so a log line keeps its first `255` characters.
  static constexpr std::size_t kLengthMax = 255;

  /**
   * @brief Appends text, as much of it as fits.
   * @param text Any text.
   * @return This line.
   */
  TextLine &operator<<(std::string_view text);

  /**
   * @brief Appends a C string.
   *
   * Without this, a string literal would take the bool overload, a standard
   * conversion beating string_view.
   *
   * @param text The string; nothing for `nullptr`.
   * @return This line.
   */
  TextLine &operator<<(const char *text);

  /**
   * @brief Appends a character, if the line has room for it.
   * @param character Any character.
   * @return This line.
   */
  TextLine &operator<<(char character);

  /**
   * @brief Appends a number in hexadecimal.
   * @param number The number and its digits.
   * @return This line.
   */
  TextLine &operator<<(Hex number);

  /**
   * @brief Appends a number with a fixed number of decimals.
   * @param number The number and its decimals; `"nan"` if it isn't one,
   *        `"big"` or `"-big"` from 1e15 on. A number that rounds to `0`
   *        has no `'-'`.
   * @return This line.
   */
  TextLine &operator<<(Fixed number);

  /// A bool says nothing in a line: write what it means instead.
  TextLine &operator<<(bool) = delete;

  /**
   * @brief Appends an unsigned number in decimal.
   * @param number The number, any value of its type.
   * @return This line.
   */
  template <std::unsigned_integral T>
  TextLine &operator<<(T number) {
    return AppendUnsigned(number);
  }

  /**
   * @brief Appends a signed number in decimal, with a `'-'` if negative.
   * @param number The number, any value of its type.
   * @return This line.
   */
  template <std::signed_integral T>
  TextLine &operator<<(T number) {
    return AppendSigned(number);
  }

  /**
   * @brief The text.
   * @return It, `0` to `kLengthMax` characters, without a terminating NUL.
   */
  [[nodiscard]] std::string_view View() const;

  /**
   * @brief The text for C interfaces.
   * @return It, terminated by a NUL, valid while the line lives.
   */
  [[nodiscard]] const char *CString() const;

private:
  /**
   * @brief Appends an unsigned number in decimal.
   * @param number The number, any 64-bit value.
   * @return This line.
   */
  TextLine &AppendUnsigned(std::uint64_t number);

  /**
   * @brief Appends a signed number in decimal.
   * @param number The number, any 64-bit value, the most negative one too.
   * @return This line.
   */
  TextLine &AppendSigned(std::int64_t number);

  /// The text and its NUL; all `0`, an empty line, at the start.
  std::array<char, kLengthMax + 1> m_Text{};
  /// The characters in it, from `0` to `kLengthMax`; `0` at the start.
  std::size_t m_nLength = 0;
};

}  // namespace prvsly

#endif  // PRVSLY_CORE_TEXT_TEXT_LINE_HPP_
