/**
 * @file cookie_test.cpp
 * @brief Tests how a cookie is found in a request's `Cookie` header (`cookie.hpp`): by its whole name, the last one if the name is there twice, and also in a header with a pair no browser would send.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-http/cookie.hpp"
#include "core/testing/check.hpp"

namespace {

using prvsly::http::CookieValue;
using prvsly::test::Check;

constexpr const char *kName = "cookie";

void TestFinding() {
  Check(CookieValue("previously_session=abc", "previously_session") == "abc", kName, "the only cookie");
  Check(CookieValue("a=1; previously_session=abc; b=2", "previously_session") == "abc", kName, "among others");
  Check(CookieValue("a=1;previously_session=abc;b=2", "previously_session") == "abc", kName, "without blanks after the semicolons");
  Check(CookieValue("  previously_session = abc  ;x=1", "previously_session") == "abc", kName, "with blanks around name and value");
  Check(CookieValue("previously_session=", "previously_session") == "", kName, "an empty value is a value");
  Check(CookieValue("previously_session=a=b", "previously_session") == "a=b", kName, "a value may hold an equals sign");
}

void TestNotFinding() {
  Check(!CookieValue("", "previously_session") && !CookieValue("a=1", "previously_session"), kName, "no cookie of that name");
  Check(!CookieValue("xpreviously_session=1; previously_session_2=1", "previously_session"), kName, "a name that only contains it is another name");
  Check(!CookieValue("previously_session", "previously_session") && !CookieValue("previously_session;a=1", "previously_session"), kName,
        "a pair without an equals sign");
}

void TestOddHeaders() {
  Check(CookieValue("previously_session=a; previously_session=b", "previously_session") == "b", kName, "the last of two wins");
  Check(CookieValue("x=y z; previously_session=abc", "previously_session") == "abc", kName, "a pair with a blank in its value does not hide the session");
  Check(CookieValue(";;; =x; previously_session=abc;", "previously_session") == "abc", kName, "empty pairs and a pair without a name are skipped");
}

}  // namespace

int main() {
  TestFinding();
  TestNotFinding();
  TestOddHeaders();
  return prvsly::test::Finish();
}
