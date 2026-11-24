/**
 * @file card_devices_test.cpp
 * @brief Tests which storage the kernel tries for its card
 *        (`card_devices.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/storage/card_devices.hpp"

#include "core/testing/check.hpp"

#include <span>

namespace {

using prvsly::card::Device;
using prvsly::card::DevicesToTry;
using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "card devices";

/** @brief A Compute Module tries its eMMC first and an SD card after it. */
void TestComputeModules() {
  for (const prvsly_board board : {PRVSLY_BOARD_CM4, PRVSLY_BOARD_CM5}) {
    const std::span<const Device> devices = DevicesToTry(board);
    Check(devices.size() == 2 && devices.front() == Device::EmbeddedMmc && devices.back() == Device::SdCard, kName,
          "a Compute Module tries the eMMC, then the SD card");
  }
}

/** @brief Every other board tries its SD card alone. */
void TestOtherBoards() {
  for (const prvsly_board board : {PRVSLY_BOARD_PI4, PRVSLY_BOARD_PI5, PRVSLY_BOARD_OTHER}) {
    const std::span<const Device> devices = DevicesToTry(board);
    Check(devices.size() == 1 && devices.front() == Device::SdCard, kName, "a board tries its SD card alone");
  }
}

}  // namespace

int main() {
  TestComputeModules();
  TestOtherBoards();
  return prvsly::test::Finish();
}
