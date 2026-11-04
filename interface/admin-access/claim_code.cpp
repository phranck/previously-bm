/**
 * @file claim_code.cpp
 * @brief The claim code: see `claim_code.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-access/claim_code.hpp"

#include "interface/admin-crypto/same_bytes.hpp"

namespace prvsly::admin {

namespace {

/// The digits a byte can give: `10`.
constexpr unsigned kDigitCount = 10;
/// The first byte that gives no digit: `250`, the largest multiple of `kDigitCount` a byte holds.
constexpr unsigned kFirstRefusedByte = 250;
/// The character of the digit `0`: `'0'`.
constexpr char kDigitZero = '0';

}  // namespace

bool ClaimCode::Draw(std::span<const std::uint8_t, kClaimCodeRandomBytes> random) {
  std::size_t drawn = 0;
  for (const std::uint8_t byte : random) {
    if (drawn == kClaimCodeDigits) {
      break;
    }
    if (byte < kFirstRefusedByte) {
      m_Digits.at(drawn++) = static_cast<char>(kDigitZero + static_cast<char>(byte % kDigitCount));
    }
  }
  m_bActive = drawn == kClaimCodeDigits;
  return m_bActive;
}

std::optional<std::string_view> ClaimCode::Text() const {
  if (!m_bActive) {
    return std::nullopt;
  }
  return std::string_view{m_Digits.data(), m_Digits.size()};
}

bool ClaimCode::Matches(std::string_view offered) const {
  if (!m_bActive || offered.size() != kClaimCodeDigits) {
    return false;
  }
  std::array<std::uint8_t, kClaimCodeDigits> offered_bytes{};
  std::array<std::uint8_t, kClaimCodeDigits> code_bytes{};
  for (std::size_t index = 0; index < kClaimCodeDigits; ++index) {
    offered_bytes.at(index) = static_cast<std::uint8_t>(offered.at(index));
    code_bytes.at(index) = static_cast<std::uint8_t>(m_Digits.at(index));
  }
  return crypto::SameBytes(offered_bytes, code_bytes);
}

void ClaimCode::Spend() {
  m_bActive = false;
  m_Digits.fill('\0');
}

}  // namespace prvsly::admin
