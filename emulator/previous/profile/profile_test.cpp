//
// profile_test.cpp
//
// Tests where the emulator's time goes (emulator/previous/profile/profile.h):
// time added up per kind is taken once and then starts from 0, a kind out
// of range is ignored, and each kind has the log's word.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "emulator/previous/profile/profile.h"
#include "core/testing/check.hpp"

#include <string_view>

namespace {

using prvsly::test::Check;

void TestAddAndTake() {
  const char *name = "add and take";
  prvsly_profile_add(PRVSLY_PROFILE_SOUND, 0.25);
  prvsly_profile_add(PRVSLY_PROFILE_SOUND, 0.5);
  prvsly_profile_add(PRVSLY_PROFILE_SLEEP, 2.0);
  Check(prvsly_profile_take(PRVSLY_PROFILE_SOUND) == 0.75, name, "the times added up");
  Check(prvsly_profile_take(PRVSLY_PROFILE_SOUND) == 0.0, name, "and from 0 again once taken");
  Check(prvsly_profile_take(PRVSLY_PROFILE_SLEEP) == 2.0, name, "each kind on its own");
  Check(prvsly_profile_take(PRVSLY_PROFILE_FRAMES) == 0.0, name, "a kind nothing was added to is 0");
}

void TestOutOfRange() {
  const char *name = "out of range";
  prvsly_profile_add(PRVSLY_PROFILE_KINDS, 1.0);
  Check(prvsly_profile_take(PRVSLY_PROFILE_KINDS) == 0.0, name, "a kind out of range is ignored");
  Check(std::string_view{prvsly_profile_name(PRVSLY_PROFILE_KINDS)}.empty(), name, "and has no word");
}

void TestNames() {
  const char *name = "names";
  Check(std::string_view{prvsly_profile_name(PRVSLY_PROFILE_FRAMES)} == "frames" &&
            std::string_view{prvsly_profile_name(PRVSLY_PROFILE_NETWORK)} == "network" &&
            std::string_view{prvsly_profile_name(PRVSLY_PROFILE_SOUND)} == "sound" &&
            std::string_view{prvsly_profile_name(PRVSLY_PROFILE_FILES)} == "files" &&
            std::string_view{prvsly_profile_name(PRVSLY_PROFILE_SLEEP)} == "sleeping",
        name, "each kind has the log's word");
}

}  // namespace

int main() {
  TestAddAndTake();
  TestOutOfRange();
  TestNames();
  return prvsly::test::Finish();
}
