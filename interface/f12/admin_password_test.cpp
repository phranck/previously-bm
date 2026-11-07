/**
 * @file admin_password_test.cpp
 * @brief Tests the F12 admin password input validation (`admin_password.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/f12/admin_password.hpp"

#include <cstddef>
#include <string>
#include <string_view>

namespace {

using prvsly::f12::AdminPasswordProblem;
using prvsly::f12::ValidateAdminPassword;
using prvsly::test::Check;

constexpr const char *kName = "f12 admin password";
constexpr std::string_view kGood = "a good password";

void TestMatchingAndMismatch() {
  Check(ValidateAdminPassword(kGood, kGood) == AdminPasswordProblem::kNone, kName, "two matching valid entries are accepted");
  Check(ValidateAdminPassword(kGood, "another good password") == AdminPasswordProblem::kMismatch, kName,
        "two different entries are rejected before any password work");
}

void TestBounds() {
  Check(ValidateAdminPassword("short", "short") == AdminPasswordProblem::kUnacceptable, kName, "seven code points are too few");
  const std::string shortest(8, 'x');
  const std::string longest(128, 'x');
  Check(ValidateAdminPassword(shortest, shortest) == AdminPasswordProblem::kNone &&
            ValidateAdminPassword(longest, longest) == AdminPasswordProblem::kNone,
        kName, "8 and 128 code points are accepted");
  const std::string too_long(129, 'x');
  Check(ValidateAdminPassword(too_long, too_long) == AdminPasswordProblem::kUnacceptable, kName, "129 code points are too many");
  std::string wide;
  for (std::size_t index = 0; index < 128; ++index) {
    wide += "\xf0\x9f\x98\x80";
  }
  Check(ValidateAdminPassword(wide, wide) == AdminPasswordProblem::kNone && ValidateAdminPassword(wide + "x", wide + "x") ==
            AdminPasswordProblem::kUnacceptable,
        kName, "the limit counts code points rather than bytes");
}

void TestMalformed() {
  Check(ValidateAdminPassword("abcdefg\xff", "abcdefg\xff") == AdminPasswordProblem::kUnacceptable, kName,
        "malformed UTF-8 is rejected");
}

}  // namespace

int main() {
  TestMatchingAndMismatch();
  TestBounds();
  TestMalformed();
  return prvsly::test::Finish();
}
