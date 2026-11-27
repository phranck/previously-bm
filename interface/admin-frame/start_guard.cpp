/**
 * @file start_guard.cpp
 * @brief The start decision and the count's file text: see `start_guard.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-frame/start_guard.hpp"

#include "core/numbers/whole_number.hpp"
#include "core/text/span_writer.hpp"
#include "core/text/trim.hpp"

#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::admin {

namespace {

constexpr std::string_view kBlanks = " \t\r\n";  ///< What may stand around the count's text (`TrimmedText()`).
constexpr char kSeparator = '=';                 ///< Between the key and the count.
constexpr char kLineEnd = '\n';                  ///< Ends the count's text.

}  // namespace

bool StartAdmin(bool setting_on, unsigned starts) { return setting_on && starts < kStartsLimit; }

bool HeldOffByStarts(bool setting_on, unsigned starts) { return setting_on && !StartAdmin(setting_on, starts); }

bool OffBootProven(double seconds_up) { return seconds_up >= kProofSeconds; }

unsigned StartsAfterStart(unsigned starts) { return starts == std::numeric_limits<unsigned>::max() ? starts : starts + 1; }

unsigned StartsRead(std::optional<std::string_view> text) {
  if (!text) {
    return kStartsAfterProof;
  }
  std::string_view line = TrimmedText(*text, kBlanks);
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

bool WriteStarts(StartsFile &file, unsigned starts) {
  std::array<char, kStartsTextBytesMax> text{};
  const std::string_view line = StartsText(starts, text);
  return !line.empty() && file.Replace(line);
}

bool ResetAdminStarts(StartsFile &file) { return WriteStarts(file, kStartsAfterProof); }

bool StartProof::Arrives() {
  if (m_bRequested) {
    return true;
  }
  m_bRequested = true;
  // During the start's span its count, already on the card, stands for the request as well.
  return !m_bStartProven || WriteStarts(*m_pFile, StartsAfterStart(m_nStartsRead));
}

SpanStep StartProof::Step(double seconds_up) {
  if (m_bRequestProven) {
    return SpanStep::kNothing;
  }
  if (m_bRequested) {
    if (!m_RequestSince) {
      m_RequestSince = seconds_up;
    }
    // A request's span never begins before the start's, so its end proves the start as well.
    if (seconds_up - *m_RequestSince < kProofSeconds) {
      return SpanStep::kNothing;
    }
    m_bStartProven = true;
    m_bRequestProven = true;
    return ResetAdminStarts(*m_pFile) ? SpanStep::kRequestProven : SpanStep::kCountNotWritten;
  }
  if (m_bStartProven || seconds_up < kProofSeconds) {
    return SpanStep::kNothing;
  }
  m_bStartProven = true;
  return ResetAdminStarts(*m_pFile) ? SpanStep::kStartProven : SpanStep::kCountNotWritten;
}

}  // namespace prvsly::admin
