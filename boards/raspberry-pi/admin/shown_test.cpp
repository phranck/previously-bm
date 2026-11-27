/**
 * @file shown_test.cpp
 * @brief Tests what the Pi shows of its admin: the claim code
 *        (`shown_claim_code.hpp`) and the port (`shown_port.hpp`).
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/shown_claim_code.hpp"
#include "boards/raspberry-pi/admin/shown_port.hpp"

#include "core/testing/check.hpp"
#include "interface/admin-access/claim_code.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace {

using prvsly::test::Check;

/// What the tests report as: `"shown"`.
constexpr const char *kName = "shown";
/// A code of `admin::kClaimCodeDigits` digits: `"12345678"`.
constexpr std::string_view kCode = "12345678";
/// A code longer than one the Pi shows: `"1234567890"`, of which it shows `kCode`.
constexpr std::string_view kLongCode = "1234567890";
/// A code shorter than `kCode`: `"987"`.
constexpr std::string_view kShortCode = "987";
/// The room of a span too small for a whole code: `4` bytes.
constexpr std::size_t kSmallRoom = 4;
/// The admin's fallback port, as the task publishes it: `8080`.
constexpr std::uint16_t kFallbackPort = 8080;

/**
 * @brief The code the Pi shows, as a string.
 * @return Its digits; empty while it shows none.
 */
std::string Shown() {
  std::array<char, prvsly::admin::kClaimCodeDigits> digits{};
  const std::size_t length = prvsly::PublishedClaimCode(digits);
  return {digits.data(), length};
}

/** @brief The Pi shows no code before one is put, then the code put, cut to its digits, and none once it is taken away. */
void TestClaimCode() {
  Check(Shown().empty(), kName, "no code is shown before the admin puts one");
  prvsly::PublishClaimCode(kCode);
  Check(Shown() == kCode, kName, "the code put is shown");
  prvsly::PublishClaimCode(kLongCode);
  Check(Shown() == kCode, kName, "a longer code is cut to the digits the Pi shows");
  prvsly::PublishClaimCode(kShortCode);
  Check(Shown() == kShortCode, kName, "a shorter code is shown without the digits of the one before");
  prvsly::PublishClaimCode(kCode);
  std::array<char, kSmallRoom> small{};
  const std::size_t copied = prvsly::PublishedClaimCode(small);
  Check(std::string_view{small.data(), copied} == kCode.substr(0, kSmallRoom), kName, "a span too small gets the code's first digits");
  prvsly::PublishClaimCode(std::nullopt);
  Check(Shown().empty(), kName, "no code is shown once the admin takes it away");
}

/** @brief The Pi shows no port before the admin listens, then the port put, and none once it is taken away. */
void TestPort() {
  Check(prvsly::PublishedAdminPort() == prvsly::kNoAdminPort, kName, "no port is shown before the admin listens");
  prvsly::PublishAdminPort(kFallbackPort);
  Check(prvsly::PublishedAdminPort() == kFallbackPort, kName, "the port put is shown");
  prvsly::PublishAdminPort(prvsly::kNoAdminPort);
  Check(prvsly::PublishedAdminPort() == prvsly::kNoAdminPort, kName, "no port is shown once it is taken away");
}

}  // namespace

/**
 * @brief Runs every test of what the Pi shows.
 * @return The check framework's result.
 */
int main() {
  TestClaimCode();
  TestPort();
  return prvsly::test::Finish();
}
