/**
 * @file card_devices.hpp
 * @brief Which storage the kernel tries for its card, and in which order.
 *
 * A Compute Module 4 or 5 starts from its eMMC, and a CM4 Lite from an SD
 * card on its carrier board. The board Circle reads tells a CM4 from a CM4
 * Lite by nothing, so the kernel tries the eMMC first and the SD card after
 * it (`Kernel::StartCard()` in `boards/raspberry-pi/kernel/pi_kernel.cpp`).
 * Every other board has only its SD card. Circle's `USE_EMBEDDED_MMC_CM` would
 * choose the eMMC for every board at build time, and does not work with the SD
 * card of a Lite, so the choice is made here at run time.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_STORAGE_CARD_DEVICES_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_STORAGE_CARD_DEVICES_HPP_

#include "host/system.h"

#include <array>
#include <span>

namespace prvsly::card {

/** @brief The storage the card's files can be on. */
enum class Device {
  /// The SD card in the board's own slot, or in a Lite's carrier board:
  /// Circle's `CEMMCDevice::SDCardOnBoard`.
  SdCard,
  /// A Compute Module's eMMC: Circle's `CEMMCDevice::EmbeddedMMC`.
  EmbeddedMmc,
};

/// What a Compute Module tries: its eMMC, then an SD card for a Lite.
inline constexpr std::array<Device, 2> kComputeModuleDevices{Device::EmbeddedMmc, Device::SdCard};
/// What every other board tries: its SD card alone.
inline constexpr std::array<Device, 1> kBoardDevices{Device::SdCard};

/**
 * @brief The storage to try for the card, first to last.
 * @param board The board (`prvsly_which_board()`).
 * @return `kComputeModuleDevices` for `PRVSLY_BOARD_CM4` and
 *         `PRVSLY_BOARD_CM5`; `kBoardDevices` for every other board.
 */
constexpr std::span<const Device> DevicesToTry(prvsly_board board) {
  if (board == PRVSLY_BOARD_CM4 || board == PRVSLY_BOARD_CM5) {
    return kComputeModuleDevices;
  }
  return kBoardDevices;
}

}  // namespace prvsly::card

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_STORAGE_CARD_DEVICES_HPP_
