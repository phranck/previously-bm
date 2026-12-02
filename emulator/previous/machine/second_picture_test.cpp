//
// second_picture_test.cpp
//
// Tests what the second display shows (emulator/previous/machine/second_picture.hpp):
// the cube's own display beside a NeXTdimension's picture, the notice on a
// NeXT with one screen; the notice drawn once and the cube's display copied
// whole when shown anew or after the notice, and nothing while the second
// display is not shown.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "emulator/previous/machine/second_picture.hpp"

#include "core/testing/check.hpp"

namespace {

namespace machine = prvsly::machine;
using machine::SecondPicture;
using machine::SecondPictureOf;
using machine::SecondStepOf;
using prvsly::test::Check;

constexpr const char *kName = "second picture";

void TestChoice() {
  Check(SecondPictureOf(true) == SecondPicture::Cube, kName,
        "a NeXTdimension's picture as the console leaves the cube's own display for the second display");
  Check(SecondPictureOf(false) == SecondPicture::Notice, kName,
        "a NeXT with one screen shows the notice on the second display");
}

void TestNotShown() {
  const machine::SecondStep step = SecondStepOf(false, SecondPicture::Notice, SecondPicture::Notice);
  Check(!step.copy_cube && !step.draw_notice && !step.drawn, kName,
        "while the second display is not shown nothing is drawn, and nothing counts as drawn");
}

void TestNotice() {
  const machine::SecondStep anew = SecondStepOf(true, std::nullopt, SecondPicture::Notice);
  Check(anew.draw_notice && !anew.copy_cube && anew.drawn == SecondPicture::Notice, kName,
        "a second display shown anew on a one-screen NeXT gets the notice drawn");
  const machine::SecondStep again = SecondStepOf(true, SecondPicture::Notice, SecondPicture::Notice);
  Check(!again.draw_notice && !again.copy_cube && again.drawn == SecondPicture::Notice, kName,
        "a notice drawn stays as it is");
  const machine::SecondStep after_cube = SecondStepOf(true, SecondPicture::Cube, SecondPicture::Notice);
  Check(after_cube.draw_notice && !after_cube.copy_cube, kName,
        "a NeXT changed to one screen draws the notice over the cube's display");
}

void TestCube() {
  const machine::SecondStep anew = SecondStepOf(true, std::nullopt, SecondPicture::Cube);
  Check(anew.copy_cube && anew.copy_whole && !anew.draw_notice && anew.drawn == SecondPicture::Cube, kName,
        "the cube's display shown anew is copied whole");
  const machine::SecondStep again = SecondStepOf(true, SecondPicture::Cube, SecondPicture::Cube);
  Check(again.copy_cube && !again.copy_whole, kName, "the cube's display shown on copies what changed");
  const machine::SecondStep after_notice = SecondStepOf(true, SecondPicture::Notice, SecondPicture::Cube);
  Check(after_notice.copy_cube && after_notice.copy_whole && !after_notice.draw_notice, kName,
        "the cube's display after the notice is copied whole over it");
}

}  // namespace

int main() {
  TestChoice();
  TestNotShown();
  TestNotice();
  TestCube();
  return prvsly::test::Finish();
}
