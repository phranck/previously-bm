/**
 * @file span_writer.cpp
 * @brief The span writer: see `span_writer.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/text/span_writer.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <concepts>
#include <memory>

namespace prvsly {

namespace {

/// The longest number as text: `20`, `18446744073709551615` and `-9223372036854775808`.
constexpr std::size_t kNumberTextMax = 20;

/**
 * @brief Writes a number in decimal.
 * @tparam Number `std::uint64_t` or `std::int64_t`.
 * @param writer The writer to append to.
 * @param value Any value of its type.
 */
template <std::integral Number>
void AppendNumber(SpanWriter &writer, Number value) {
  std::array<char, kNumberTextMax> digits{};
  const std::to_chars_result result = std::to_chars(digits.data(), std::to_address(digits.end()), value);
  writer.Append({digits.data(), static_cast<std::size_t>(result.ptr - digits.data())});
}

}  // namespace

void SpanWriter::Append(std::string_view text) {
  if (m_bFailed || text.size() > m_Out.size() - m_nSize) {
    Fail();
    return;
  }
  std::copy(text.begin(), text.end(), m_Out.subspan(m_nSize).begin());
  m_nSize += text.size();
}

void SpanWriter::AppendUnsigned(std::uint64_t value) { AppendNumber(*this, value); }

void SpanWriter::AppendSigned(std::int64_t value) { AppendNumber(*this, value); }

}  // namespace prvsly
