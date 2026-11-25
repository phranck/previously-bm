/**
 * @file shown_board_name_test.cpp
 * @brief Tests the Pi's name as a person reads it (`shown_board_name.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/kernel/shown_board_name.hpp"
#include "core/testing/check.hpp"

#include <string_view>

namespace {

using prvsly::ShownBoardName;
using prvsly::test::Check;

constexpr const char *kName = "shown board name";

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
  TestAComputeModuleReadsAsARaspberryPi();
  TestEveryOtherBoardKeepsCirclesName();
  return prvsly::test::Finish();
}
