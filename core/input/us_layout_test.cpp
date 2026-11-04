//
// us_layout_test.cpp
//
// Tests the US keyboard's layout (core/input/us_layout.hpp): the keys for
// letters, digits and symbols with and without Shift, the space bar and
// Return, the characters those keys type, and that both directions agree
// for every character a key types.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/input/us_layout.hpp"

#include "core/input/usages.h"
#include "core/testing/check.hpp"

#include <optional>

namespace {

using prvsly::input::TypedKey;
using prvsly::input::UsCharacter;
using prvsly::input::UsKey;
using prvsly::test::Check;

constexpr const char *kName = "us layout";
/// The printable ASCII characters, from the space to the tilde.
constexpr char kFirstPrintable = ' ';
constexpr char kLastPrintable = '~';  ///< As `kFirstPrintable`.

void TestKeys() {
  Check(UsKey('a')->usage == 0x04 && !UsKey('a')->shift && UsKey('Z')->usage == 0x1D && UsKey('Z')->shift, kName,
        "letters, capitals with Shift");
  Check(UsKey('1')->usage == 0x1E && UsKey('0')->usage == 0x27 && UsKey('!')->usage == 0x1E && UsKey('!')->shift, kName,
        "digits, and their symbols with Shift");
  Check(UsKey('/')->usage == 0x38 && UsKey('?')->shift && UsKey(' ')->usage == 0x2C && UsKey('\n')->usage == PRVSLY_USAGE_RETURN,
        kName, "symbols, space and Return");
  Check(!UsKey('\t'), kName, "nothing for a character the keyboard has no key for");
}

void TestCharacters() {
  Check(UsCharacter(0x04, false) == 'a' && UsCharacter(0x1D, true) == 'Z' && UsCharacter(0x27, false) == '0' &&
            UsCharacter(0x1E, true) == '!' && UsCharacter(0x2D, true) == '_' && UsCharacter(PRVSLY_USAGE_SPACE, true) == ' ',
        kName, "a key types its letter, digit, symbol or space, Shift its upper half");
  Check(!UsCharacter(PRVSLY_USAGE_RETURN, false) && !UsCharacter(PRVSLY_USAGE_TAB, false) &&
            !UsCharacter(PRVSLY_USAGE_F12, false) && !UsCharacter(0x32, false) && !UsCharacter(0x1000, false),
        kName, "Return, Tab, F12, the US keyboard's missing 0x32 and no key type nothing");
}

void TestBothWays() {
  bool agree = true;
  for (char character = kFirstPrintable; character <= kLastPrintable; ++character) {
    const std::optional<TypedKey> key = UsKey(character);
    agree = agree && key && UsCharacter(key->usage, key->shift) == character;
  }
  Check(agree, kName, "every printable ASCII character has a key, and that key types it");
}

}  // namespace

int main() {
  TestKeys();
  TestCharacters();
  TestBothWays();
  return prvsly::test::Finish();
}
