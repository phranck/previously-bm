/**
 * @file trim_test.cpp
 * @brief Tests the blanks cut from the ends of a text (`trim.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "core/text/trim.hpp"

namespace {

using prvsly::TrimmedText;
using prvsly::test::Check;

constexpr const char *kName = "trim";

void TestTrim() {
  Check(TrimmedText("  a b \t", " \t") == "a b", kName, "the blanks at both ends go, the ones inside stay");
  Check(TrimmedText("abc", " \t") == "abc", kName, "a text without blanks stays as it is");
  Check(TrimmedText(" \t \t", " \t").empty() && TrimmedText("", " \t").empty(), kName, "a text of blanks only, and an empty one, end up empty");
  Check(TrimmedText("\r a=b\r", " \t\r") == "a=b", kName, "the set of blanks is the caller's");
  Check(TrimmedText("\r a", " \t") == "\r a", kName, "a character outside the set stays, and so does what is behind it");
  Check(TrimmedText("a ", "") == "a ", kName, "an empty set cuts nothing");
}

}  // namespace

int main() {
  TestTrim();
  return prvsly::test::Finish();
}
