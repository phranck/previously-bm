/**
 * @file supply_voltage.cpp
 * @brief The supply voltage out of the firmware's answer: see `supply_voltage.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-board/supply_voltage.hpp"

#include <algorithm>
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
 * @brief The decimal digits a text begins with.
 * @param text The text.
 * @return The front of @p text up to its first character that is no digit; empty where @p text begins with none.
 */
std::string_view LeadingDigits(std::string_view text) {
  const auto end = std::find_if_not(text.begin(), text.end(), IsDigit);
  return text.substr(0, static_cast<std::size_t>(end - text.begin()));
}

/**
 * @brief A decimal number followed by `kVolts`, read from the start of a text.
 * @param text The text after `kReadingValue`.
 * @return The number; none where @p text does not begin with at least one digit, an optional `kDecimalPoint` with more digits, and `kVolts`.
 */
std::optional<double> VoltsAtStart(std::string_view text) {
  const std::string_view whole = LeadingDigits(text);
  text.remove_prefix(whole.size());
  double volts = 0.0;
  for (const char digit : whole) {
    volts = volts * kDecimalBase + DigitValue(digit);
  }
  std::size_t digits = whole.size();
  if (text.starts_with(kDecimalPoint)) {
    text.remove_prefix(sizeof kDecimalPoint);
    const std::string_view fraction = LeadingDigits(text);
    text.remove_prefix(fraction.size());
    double place = 1.0;
    for (const char digit : fraction) {
      place /= kDecimalBase;
      volts += DigitValue(digit) * place;
    }
    digits += fraction.size();
  }
  if (digits == 0 || !text.starts_with(kVolts)) {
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
  std::string_view rest = answer.substr(start + kReadingStart.size());
  rest.remove_prefix(LeadingDigits(rest).size());
  if (!rest.starts_with(kReadingValue)) {
    return std::nullopt;
  }
  return VoltsAtStart(rest.substr(kReadingValue.size()));
}

}  // namespace prvsly::admin
