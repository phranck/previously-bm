//
// us_layout_test.cpp
//
// Tests the US keyboard's layout (core/input/us_layout.hpp): the keys for
// letters, digits and symbols with and without Shift, the space bar and
// Return. keyboard_layout_test.cpp checks that each key types its character.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/input/us_layout.hpp"

#include "core/input/usages.h"
#include "core/testing/check.hpp"

namespace {

using prvsly::input::UsKey;
using prvsly::test::Check;

constexpr const char *kName = "us layout";

void TestKeys() {
  Check(UsKey('a')->usage == 0x04 && !UsKey('a')->shift && UsKey('Z')->usage == 0x1D && UsKey('Z')->shift, kName,
        "letters, capitals with Shift");
  Check(UsKey('1')->usage == 0x1E && UsKey('0')->usage == 0x27 && UsKey('!')->usage == 0x1E && UsKey('!')->shift, kName,
        "digits, and their symbols with Shift");
  Check(UsKey('/')->usage == 0x38 && UsKey('?')->shift && UsKey(' ')->usage == 0x2C && UsKey('\n')->usage == PRVSLY_USAGE_RETURN,
        kName, "symbols, space and Return");
  Check(!UsKey('\t'), kName, "nothing for a character the keyboard has no key for");
}

}  // namespace

int main() {
  TestKeys();
  return prvsly::test::Finish();
}
