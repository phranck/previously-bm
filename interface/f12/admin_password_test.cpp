//
// admin_password_test.cpp
//
// Tests what the Cockpit's Administration panel makes of its two admin
// password entries (interface/f12/admin_password.hpp): two equal entries of an
// acceptable password pass, two that differ are a mismatch before any rule is
// asked, and the rule is the admin's own, 8 to 128 code points of valid UTF-8,
// counted in code points rather than bytes. Set Password... can be pressed
// once both entries hold the shortest password. The panel's words for that
// rule name the admin's own numbers.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/f12/admin_password.hpp"

#include "interface/admin-access/password.hpp"
#include "interface/f12/menu_layout.hpp"

#include "core/testing/check.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::f12::AdminPasswordProblem;
using prvsly::f12::AdminPasswordsLongEnough;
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

/** @brief Set Password... can be pressed once both entries hold the shortest
 *         password, counted in code points, equal or not (#819). */
void TestLongEnough() {
  const std::string too_short(prvsly::admin::kPasswordShortest - 1, kLetter);
  const std::string shortest(prvsly::admin::kPasswordShortest, kLetter);
  Check(!AdminPasswordsLongEnough(too_short, too_short), kName, "seven code points in both leave Set Password... disabled");
  Check(!AdminPasswordsLongEnough(shortest, too_short) && !AdminPasswordsLongEnough(too_short, shortest), kName,
        "either entry too short leaves it disabled");
  Check(AdminPasswordsLongEnough(shortest, kOther), kName, "two long enough entries enable it even where they differ");
  const std::string wide = Repeated(kWide, prvsly::admin::kPasswordShortest);
  Check(AdminPasswordsLongEnough(wide, wide), kName, "eight code points of four bytes each are long enough");
}

/** @brief Text that is not UTF-8 is never a password. */
void TestMalformed() {
  std::string broken(prvsly::admin::kPasswordShortest, kLetter);
  broken.back() = kNotUtf8;
  Check(ValidateAdminPassword(broken, broken) == AdminPasswordProblem::kUnacceptable, kName, "malformed UTF-8 is refused");
}

/**
 * @brief The whole numbers a text writes in decimal digits, in order.
 * @param text Any words.
 * @return Each run of digits as a number; none for words without digits.
 */
std::vector<std::size_t> NumbersIn(std::string_view text) {
  std::vector<std::size_t> numbers;
  const char *at = text.data();
  const char *const end = text.data() + text.size();
  while (at != end) {
    if (std::isdigit(static_cast<unsigned char>(*at)) == 0) {
      ++at;
      continue;
    }
    std::size_t number = 0;
    at = std::from_chars(at, end, number).ptr;
    numbers.push_back(number);
  }
  return numbers;
}

/** @brief The words that state the password's rule give the admin's own numbers. */
void TestRuleWords() {
  const std::vector<std::size_t> rule{prvsly::admin::kPasswordShortest, prvsly::admin::kPasswordLongest};
  const std::span<const prvsly::f12::Part> parts = prvsly::f12::LayoutOf(prvsly::f12::PanelId::Administration).parts;
  const auto note = std::ranges::find_if(parts, [](const prvsly::f12::Part &part) {
    return part.kind == prvsly::f12::PartKind::Note && part.setting == prvsly::f12::Setting::AdminPassword;
  });
  Check(note != parts.end() && NumbersIn(note->text) == rule, kName,
        "the note under New Password names kPasswordShortest and kPasswordLongest");
}

}  // namespace

int main() {
  TestMatching();
  TestBounds();
  TestLongEnough();
  TestMalformed();
  TestRuleWords();
  return prvsly::test::Finish();
}
