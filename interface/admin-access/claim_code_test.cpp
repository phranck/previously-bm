/**
 * @file claim_code_test.cpp
 * @brief Tests the code a machine without a password is claimed with (`claim_code.hpp`): its digits from random bytes, what matches it, and that it is spent once.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-access/claim_code.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace {

using prvsly::admin::ClaimCode;
using prvsly::admin::kClaimCodeDigits;
using prvsly::admin::kClaimCodeRandomBytes;
using prvsly::test::Check;

constexpr const char *kName = "claim code";
/// The first byte a digit is not taken from: `250`, since `250` to `255` would make the digits `0` to `5` likelier than the others.
constexpr std::uint8_t kFirstRefused = 250;

/**
 * @brief Random bytes that make the code `12345678`, with refused bytes between them.
 * @return The bytes.
 */
std::array<std::uint8_t, kClaimCodeRandomBytes> Bytes() {
  std::array<std::uint8_t, kClaimCodeRandomBytes> bytes{};
  const std::array<std::uint8_t, 10> start{21, kFirstRefused, 32, 255, 43, 54, 65, 76, 87, 98};
  std::copy(start.begin(), start.end(), bytes.begin());
  return bytes;
}

void TestTheDigits() {
  ClaimCode code;
  Check(!code.Text().has_value(), kName, "a code not drawn yet is none");
  Check(code.Draw(Bytes()) && code.Text() == "12345678" && code.Text()->size() == kClaimCodeDigits, kName,
        "each byte below 250 gives its last digit, and the bytes from 250 up are left out");
  std::array<std::uint8_t, kClaimCodeRandomBytes> refused{};
  refused.fill(kFirstRefused);
  ClaimCode none;
  Check(!none.Draw(refused) && !none.Text().has_value(), kName, "bytes that give too few digits draw no code");
}

void TestWhatMatches() {
  ClaimCode code;
  Check(code.Draw(Bytes()), kName, "a code is drawn");
  Check(code.Matches("12345678"), kName, "the code matches");
  Check(!code.Matches("12345679") && !code.Matches("1234567") && !code.Matches("123456789") && !code.Matches(""), kName,
        "nothing else does: a digit off, one short, one long, empty");
  ClaimCode never;
  Check(!never.Matches("") && !never.Matches("12345678"), kName, "a code never drawn matches nothing");
}

void TestItIsSpentOnce() {
  ClaimCode code;
  Check(code.Draw(Bytes()) && code.Matches("12345678"), kName, "a code matches until it is spent");
  code.Spend();
  Check(!code.Text().has_value() && !code.Matches("12345678"), kName, "a spent code is gone and matches nothing");
}

}  // namespace

int main() {
  TestTheDigits();
  TestWhatMatches();
  TestItIsSpentOnce();
  return prvsly::test::Finish();
}
