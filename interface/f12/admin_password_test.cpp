//
// admin_password_test.cpp
//
// Tests what the F12 menu's Administration panel makes of its two admin
// password entries (interface/f12/admin_password.hpp): two equal entries of an
// acceptable password pass, two that differ are a mismatch before any rule is
// asked, and the rule is the admin's own, 8 to 128 code points of valid UTF-8,
// counted in code points rather than bytes.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/f12/admin_password.hpp"

#include "interface/admin-access/password.hpp"

#include "core/testing/check.hpp"

#include <cstddef>
#include <string>
#include <string_view>

namespace {

using prvsly::f12::AdminPasswordProblem;
using prvsly::f12::ValidateAdminPassword;
using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "f12 admin password";
/// A password the admin accepts.
constexpr std::string_view kGood = "a good password";
/// Another one it accepts, which differs from `kGood`.
constexpr std::string_view kOther = "another good password";
/// One byte that begins no UTF-8 sequence: `0xFF`.
constexpr char kNotUtf8 = '\xFF';
/// One code point that takes UTF-8's widest form, four bytes: U+1F600.
constexpr std::string_view kWide = "\xF0\x9F\x98\x80";
/// A letter, one byte and one code point.
constexpr char kLetter = 'x';

/**
 * @brief A text of one piece repeated.
 * @param piece The piece.
 * @param count How many times.
 * @return The text.
 */
std::string Repeated(std::string_view piece, std::size_t count) {
  std::string text;
  for (std::size_t index = 0; index < count; ++index) {
    text += piece;
  }
  return text;
}

/** @brief Two equal acceptable entries pass, two that differ do not. */
void TestMatching() {
  Check(ValidateAdminPassword(kGood, kGood) == AdminPasswordProblem::kNone, kName, "two equal entries of a good password pass");
  Check(ValidateAdminPassword(kGood, kOther) == AdminPasswordProblem::kMismatch, kName, "two different entries are a mismatch");
  const std::string short_text(prvsly::admin::kPasswordShortest - 1, kLetter);
  Check(ValidateAdminPassword(short_text, kGood) == AdminPasswordProblem::kMismatch, kName,
        "a mismatch is told before the rule, whichever entry breaks it");
}

/** @brief The rule's ends, in code points. */
void TestBounds() {
  const std::string too_short(prvsly::admin::kPasswordShortest - 1, kLetter);
  const std::string shortest(prvsly::admin::kPasswordShortest, kLetter);
  const std::string longest(prvsly::admin::kPasswordLongest, kLetter);
  const std::string too_long(prvsly::admin::kPasswordLongest + 1, kLetter);
  Check(ValidateAdminPassword(too_short, too_short) == AdminPasswordProblem::kUnacceptable, kName, "seven code points are too few");
  Check(ValidateAdminPassword(shortest, shortest) == AdminPasswordProblem::kNone &&
            ValidateAdminPassword(longest, longest) == AdminPasswordProblem::kNone,
        kName, "8 and 128 code points pass");
  Check(ValidateAdminPassword(too_long, too_long) == AdminPasswordProblem::kUnacceptable, kName, "129 code points are too many");
  const std::string wide = Repeated(kWide, prvsly::admin::kPasswordLongest);
  const std::string wider = wide + kLetter;
  Check(ValidateAdminPassword(wide, wide) == AdminPasswordProblem::kNone &&
            ValidateAdminPassword(wider, wider) == AdminPasswordProblem::kUnacceptable,
        kName, "the rule counts code points, 128 of four bytes each passing and one more not");
}

/** @brief Text that is not UTF-8 is never a password. */
void TestMalformed() {
  std::string broken(prvsly::admin::kPasswordShortest, kLetter);
  broken.back() = kNotUtf8;
  Check(ValidateAdminPassword(broken, broken) == AdminPasswordProblem::kUnacceptable, kName, "malformed UTF-8 is refused");
}

}  // namespace

int main() {
  TestMatching();
  TestBounds();
  TestMalformed();
  return prvsly::test::Finish();
}
