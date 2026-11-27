//
// profile_test.cpp
//
// Tests where the emulator's time goes (emulator/previous/profile/profile.h):
// time added up per kind is taken once and then starts from 0, a kind out
// of range is ignored, a total keeps what was taken, and each kind has the
// log's word; and the same, totals apart, for the parts of showing the
// frames, which are counted apart from the kinds.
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

void TestTotals() {
  const char *name = "totals";
  const double before = prvsly_profile_total(PRVSLY_PROFILE_NETWORK);
  prvsly_profile_add(PRVSLY_PROFILE_NETWORK, 0.25);
  static_cast<void>(prvsly_profile_take(PRVSLY_PROFILE_NETWORK));
  prvsly_profile_add(PRVSLY_PROFILE_NETWORK, 0.5);
  Check(prvsly_profile_total(PRVSLY_PROFILE_NETWORK) - before == 0.75, name, "a total keeps what a take took");
  Check(prvsly_profile_take(PRVSLY_PROFILE_NETWORK) == 0.5, name, "and the take only what came since");
  Check(prvsly_profile_total(PRVSLY_PROFILE_KINDS) == 0.0, name, "a kind out of range has no total");
}

void TestNames() {
  const char *name = "names";
  Check(std::string_view{prvsly_profile_name(PRVSLY_PROFILE_FRAMES)} == "frames" &&
            std::string_view{prvsly_profile_name(PRVSLY_PROFILE_NETWORK)} == "network" &&
            std::string_view{prvsly_profile_name(PRVSLY_PROFILE_SOUND)} == "sound" &&
            std::string_view{prvsly_profile_name(PRVSLY_PROFILE_FILES)} == "files" &&
            std::string_view{prvsly_profile_name(PRVSLY_PROFILE_DISK)} == "disk" &&
            std::string_view{prvsly_profile_name(PRVSLY_PROFILE_SLEEP)} == "sleeping",
        name, "each kind has the log's word");
}

void TestFrameParts() {
  const char *name = "frame parts";
  prvsly_frame_part_add(PRVSLY_FRAME_COPY, 0.25);
  prvsly_frame_part_add(PRVSLY_FRAME_COPY, 0.5);
  prvsly_frame_part_add(PRVSLY_FRAME_PICTURE, 2.0);
  prvsly_profile_add(PRVSLY_PROFILE_FRAMES, 4.0);
  Check(prvsly_frame_part_take(PRVSLY_FRAME_COPY) == 0.75, name, "a part's times added up");
  Check(prvsly_frame_part_take(PRVSLY_FRAME_COPY) == 0.0, name, "and from 0 again once taken");
  Check(prvsly_frame_part_take(PRVSLY_FRAME_PICTURE) == 2.0, name, "each part on its own");
  Check(prvsly_frame_part_take(PRVSLY_FRAME_OVERLAY) == 0.0, name, "a part nothing was added to is 0");
  Check(prvsly_profile_take(PRVSLY_PROFILE_FRAMES) == 4.0, name, "and the kinds are counted apart from the parts");
}

void TestFramePartsOutOfRange() {
  const char *name = "frame parts out of range";
  prvsly_frame_part_add(PRVSLY_FRAME_PARTS, 1.0);
  Check(prvsly_frame_part_take(PRVSLY_FRAME_PARTS) == 0.0, name, "a part out of range is ignored");
  Check(std::string_view{prvsly_frame_part_name(PRVSLY_FRAME_PARTS)}.empty(), name, "and has no word");
  Check(prvsly_frame_part_take(PRVSLY_FRAME_COPY) == 0.0 && prvsly_frame_part_take(PRVSLY_FRAME_PICTURE) == 0.0, name,
        "and adds to no part beside it");
}

void TestFramePartNames() {
  const char *name = "frame part names";
  Check(std::string_view{prvsly_frame_part_name(PRVSLY_FRAME_COPY)} == "copy" &&
            std::string_view{prvsly_frame_part_name(PRVSLY_FRAME_OVERLAY)} == "overlay" &&
            std::string_view{prvsly_frame_part_name(PRVSLY_FRAME_CAPTURE)} == "capture" &&
            std::string_view{prvsly_frame_part_name(PRVSLY_FRAME_TASKS)} == "tasks" &&
            std::string_view{prvsly_frame_part_name(PRVSLY_FRAME_LOG)} == "log" &&
            std::string_view{prvsly_frame_part_name(PRVSLY_FRAME_PICTURE)} == "picture",
        name, "each part has the log's word");
}

}  // namespace

int main() {
  TestAddAndTake();
  TestOutOfRange();
  TestTotals();
  TestNames();
  TestFrameParts();
  TestFramePartsOutOfRange();
  TestFramePartNames();
  return prvsly::test::Finish();
}
