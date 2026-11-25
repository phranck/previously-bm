/**
 * @file board_name_test.cpp
 * @brief Tests the names of the boards (`board_name.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-board/board_name.hpp"

namespace {

using prvsly::admin::BoardName;
using prvsly::test::Check;

constexpr const char *kName = "board name";

void TestEveryBoardTheInterfaceDrawsHasItsName() {
  Check(BoardName(PRVSLY_BOARD_PI4) == "pi4", kName, "a Pi 4 is pi4");
  Check(BoardName(PRVSLY_BOARD_PI5) == "pi5", kName, "a Pi 5 is pi5");
  Check(BoardName(PRVSLY_BOARD_CM4) == "cm4", kName, "a Compute Module 4 is cm4");
  Check(BoardName(PRVSLY_BOARD_CM5) == "cm5", kName, "a Compute Module 5 is cm5");
}

void TestABoardWithoutADrawingHasNoName() {
  Check(BoardName(PRVSLY_BOARD_OTHER).empty(), kName, "any other board, a Pi 400 among them, has none");
}

}  // namespace

int main() {
  TestEveryBoardTheInterfaceDrawsHasItsName();
  TestABoardWithoutADrawingHasNoName();
  return prvsly::test::Finish();
}
