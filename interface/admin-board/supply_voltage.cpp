/**
 * @file supply_voltage.cpp
 * @brief The supply voltage out of the firmware's answer: see `supply_voltage.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-board/supply_voltage.hpp"

#include <cstddef>
#include <optional>
#include <string_view>

namespace prvsly::admin {

namespace {

/// What stands in front of the channel's number in its line: `"EXT5V_V volt("`.
constexpr std::string_view kReadingStart = "EXT5V_V volt(";

/// What stands between the channel's number and the reading: `")="`.
constexpr std::string_view kReadingValue = ")=";

/// The unit that ends the reading: `'V'`.
constexpr char kVolts = 'V';

/// The point between the whole volts and their fraction: `'.'`.
constexpr char kDecimalPoint = '.';

/// The base the reading is written in: `10`.
constexpr double kDecimalBase = 10.0;

/**
 * @brief Whether a character is a decimal digit.
 * @param character The character.
 * @return `true` for `0` to `9`.
 */
constexpr bool IsDigit(char character) { return character >= '0' && character <= '9'; }

/**
 * @brief The value of a decimal digit.
 * @param digit A character for which `IsDigit()` is `true`.
 * @return Its value, from `0` to `9`.
 */
constexpr double DigitValue(char digit) { return static_cast<double>(digit - '0'); }

/**
 * @brief A decimal number followed by `kVolts`, read from the start of a text.
 * @param text The text after `kReadingValue`.
 * @return The number; none where @p text does not begin with at least one digit, an optional `kDecimalPoint` with more digits, and `kVolts`.
 */
std::optional<double> VoltsAtStart(std::string_view text) {
  std::size_t at = 0;
  double volts = 0.0;
  std::size_t digits = 0;
  for (; at < text.size() && IsDigit(text[at]); ++at, ++digits) {
    volts = volts * kDecimalBase + DigitValue(text[at]);
  }
  if (at < text.size() && text[at] == kDecimalPoint) {
    double place = 1.0;
    for (++at; at < text.size() && IsDigit(text[at]); ++at, ++digits) {
      place /= kDecimalBase;
      volts += DigitValue(text[at]) * place;
    }
  }
  if (digits == 0 || at >= text.size() || text[at] != kVolts) {
    return std::nullopt;
  }
  return volts;
}

}  // namespace

std::optional<double> SupplyVoltsFromAnswer(std::string_view answer) {
  const std::size_t start = answer.find(kReadingStart);
  if (start == std::string_view::npos) {
    return std::nullopt;
  }
  // The channel's number stands between the two, and nothing else does.
  std::size_t at = start + kReadingStart.size();
  while (at < answer.size() && IsDigit(answer[at])) {
    ++at;
  }
  if (answer.substr(at, kReadingValue.size()) != kReadingValue) {
    return std::nullopt;
  }
  return VoltsAtStart(answer.substr(at + kReadingValue.size()));
}

}  // namespace prvsly::admin
