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
using prvsly::admin::ShownBoardName;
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

void TestAComputeModuleReadsAsARaspberryPi() {
  Check(std::string_view{ShownBoardName("Compute Module 4")} == "Raspberry Pi CM4", kName, "a Compute Module 4 shows as Raspberry Pi CM4");
  Check(std::string_view{ShownBoardName("Compute Module 4S")} == "Raspberry Pi CM4S", kName, "a Compute Module 4S shows as Raspberry Pi CM4S");
  Check(std::string_view{ShownBoardName("Compute Module 5")} == "Raspberry Pi CM5", kName, "a Compute Module 5 shows as Raspberry Pi CM5");
  Check(std::string_view{ShownBoardName("Compute Module 5 Lite")} == "Raspberry Pi CM5 Lite", kName, "a Compute Module 5 Lite shows as Raspberry Pi CM5 Lite");
}

void TestEveryOtherBoardKeepsCirclesName() {
  constexpr const char *kPi5 = "Raspberry Pi 5";
  Check(ShownBoardName(kPi5) == kPi5, kName, "a Pi 5 keeps Circle's name");
  Check(std::string_view{ShownBoardName("Compute Module 3+")} == "Compute Module 3+", kName, "a board Previously does not run on keeps it too");
}

}  // namespace

int main() {
  TestEveryBoardTheInterfaceDrawsHasItsName();
  TestABoardWithoutADrawingHasNoName();
  TestAComputeModuleReadsAsARaspberryPi();
  TestEveryOtherBoardKeepsCirclesName();
  return prvsly::test::Finish();
}
