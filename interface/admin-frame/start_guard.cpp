/**
 * @file start_guard.cpp
 * @brief The start decision and the count's file text: see `start_guard.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-frame/start_guard.hpp"

#include "core/numbers/whole_number.hpp"
#include "core/text/span_writer.hpp"

#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::admin {

namespace {

constexpr std::string_view kBlanks = " \t\r\n";  ///< What may stand around the count's text.
constexpr char kSeparator = '=';                 ///< Between the key and the count.
constexpr char kLineEnd = '\n';                  ///< Ends the count's text.

/**
 * @brief The text without the blanks around it.
 * @param text Any text.
 * @return @p text without the characters of `kBlanks` at both ends.
 */
std::string_view Trimmed(std::string_view text) {
  const std::size_t first = text.find_first_not_of(kBlanks);
  if (first == std::string_view::npos) {
    return {};
  }
  return text.substr(first, text.find_last_not_of(kBlanks) - first + 1);
}

}  // namespace

bool StartAdmin(bool setting_on, unsigned starts) { return setting_on && starts < kStartsLimit; }

bool HeldOffByStarts(bool setting_on, unsigned starts) { return setting_on && !StartAdmin(setting_on, starts); }

bool ProofReached(std::uint64_t answered, double seconds_up) { return answered > 0 && seconds_up >= kProofSeconds; }

bool OffBootProven(double seconds_up) { return seconds_up >= kProofSeconds; }

unsigned StartsAfterStart(unsigned starts) { return starts == std::numeric_limits<unsigned>::max() ? starts : starts + 1; }

unsigned StartsRead(std::optional<std::string_view> text) {
  if (!text) {
    return kStartsAfterProof;
  }
  std::string_view line = Trimmed(*text);
  if (!line.starts_with(kStartsKey)) {
    return kStartsLimit;
  }
  line.remove_prefix(kStartsKey.size());
  if (!line.starts_with(kSeparator)) {
    return kStartsLimit;
  }
  line.remove_prefix(1);
  return WholeNumber<unsigned>(line).value_or(kStartsLimit);
}

std::string_view StartsText(unsigned starts, std::span<char> out) {
  SpanWriter writer(out);
  writer.Append(kStartsKey);
  writer.Append({&kSeparator, 1});
  writer.AppendUnsigned(starts);
  writer.Append({&kLineEnd, 1});
  return writer.Failed() ? std::string_view{} : writer.Written();
}

bool ResetAdminStarts(StartsFile &file) {
  std::array<char, kStartsTextBytesMax> text{};
  const std::string_view line = StartsText(kStartsAfterProof, text);
  return !line.empty() && file.Replace(line);
}

}  // namespace prvsly::admin
