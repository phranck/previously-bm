/**
 * @file shown_claim_code.cpp
 * @brief The admin's claim code as the Pi shows it: see `shown_claim_code.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/shown_claim_code.hpp"

#include "interface/admin-access/claim_code.hpp"

#include <algorithm>
#include <array>
#include <cstddef>

namespace prvsly {

namespace {

/** @brief The code the Pi shows. */
struct Shown {
  std::array<char, admin::kClaimCodeDigits> digits{};  ///< The digits; all `0` bytes at the start.
  std::size_t length = 0;                              ///< The digits in `digits`; `0`, no code, at the start.
};

/// The one code shown.
Shown s_Shown;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one code the Pi shows, see the header

}  // namespace

void PublishClaimCode(std::optional<std::string_view> code) {
  s_Shown.length = code ? std::min(code->size(), s_Shown.digits.size()) : 0;
  if (code) {
    std::copy_n(code->begin(), s_Shown.length, s_Shown.digits.begin());
  }
}

std::optional<std::string_view> PublishedClaimCode() {
  if (s_Shown.length == 0) {
    return std::nullopt;
  }
  return std::string_view{s_Shown.digits.data(), s_Shown.length};
}

}  // namespace prvsly
