//
// any_case_test.cpp
//
// Tests texts compared in any case (core/text/any_case.hpp): the same, one
// in another, one at another's end, and the alphabet's order, each with
// capitals and small letters mixed, and with bytes past ASCII as they are.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "core/text/any_case.hpp"

namespace {

using prvsly::test::Check;

constexpr const char *kName = "any case";

void TestEqual() {
  Check(prvsly::EqualAnyCase("NeXTSTEP-3.3.DD", "nextstep-3.3.dd") && prvsly::EqualAnyCase("", ""), kName,
        "capitals and small letters are the same");
  Check(!prvsly::EqualAnyCase("dd", "d") && !prvsly::EqualAnyCase("sd", "fd"), kName, "another length or letter is not");
  Check(!prvsly::EqualAnyCase("\xC3\x84", "\xC3\xA4"), kName, "bytes past ASCII compare as they are");
  Check(!prvsly::EqualAnyCase("[", "{") && !prvsly::EqualAnyCase("@", "`"), kName, "characters 32 apart that are no letters differ");
}

void TestContainsAndEnds() {
  Check(prvsly::ContainsAnyCase("Rev_3.3_V74.bin", "v74") && prvsly::ContainsAnyCase("", "") &&
            !prvsly::ContainsAnyCase("Rev_2.5_v66.bin", "v74"),
        kName, "one text in another, an empty one in every text");
  Check(prvsly::EndsAnyCase("Rev_2.5_v66.BIN", ".bin") && !prvsly::EndsAnyCase("bin", ".bin"), kName,
        "a text at another's end, never at a shorter one's");
}

void TestBefore() {
  Check(prvsly::BeforeAnyCase("Rev_1.0", "rev_1.2") && !prvsly::BeforeAnyCase("rev_1.2", "Rev_1.0") &&
            prvsly::BeforeAnyCase("disks", "Disks2") && !prvsly::BeforeAnyCase("ROMS", "roms"),
        kName, "the alphabet's order in any case, a text before the longer one it begins, two the same neither");
}

}  // namespace

int main() {
  TestEqual();
  TestContainsAndEnds();
  TestBefore();
  return prvsly::test::Finish();
}
