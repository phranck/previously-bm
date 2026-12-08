/**
 * @file card_devices_test.cpp
 * @brief Tests which storage the kernel tries for its card, and the volume
 *        each one is (`card_devices.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/storage/card_devices.hpp"

#include "core/testing/check.hpp"

#include <cstdint>
#include <cstring>
#include <optional>
#include <span>

namespace {

using prvsly::card::Device;
using prvsly::card::DevicesToTry;
using prvsly::card::GrowsPartition;
using prvsly::card::kBootModeSdCard;
using prvsly::card::kBootModeUsbMsd;
using prvsly::card::kSdVolume;
using prvsly::card::kUsbVolume;
using prvsly::card::VolumeOf;
using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "card devices";

/// `boot-mode` `2`, a network start: a mode that is neither the SD card nor
/// USB, so the board's own storage comes first.
constexpr std::uint32_t kBootModeNetwork = 0x2;
/// `boot-mode` `5`, `BCM-USB-MSD`: USB 2 through a controller Circle does
/// not drive on a Pi 4, so it keeps the board's own storage first.
constexpr std::uint32_t kBootModeBcmUsbMsd = 0x5;

/// Every `boot-mode` that keeps the board's own storage first, and the
/// device tree that has none.
constexpr std::optional<std::uint32_t> kOwnStorageFirstModes[] = {
    std::nullopt,
    kBootModeSdCard,
    kBootModeNetwork,
    kBootModeBcmUsbMsd,
};

/// The Compute Modules, which have an eMMC.
constexpr prvsly_board kComputeModules[] = {PRVSLY_BOARD_CM4, PRVSLY_BOARD_CM5};
/// The boards without an eMMC.
constexpr prvsly_board kOtherBoards[] = {PRVSLY_BOARD_PI4, PRVSLY_BOARD_PI5, PRVSLY_BOARD_OTHER};

/**
 * @brief Whether a list of storage is exactly the expected one.
 * @param devices What `DevicesToTry()` returned.
 * @param expected The order the test expects.
 * @return `true` when both have the same storage in the same order.
 */
bool Equal(std::span<const Device> devices, std::span<const Device> expected) {
  if (devices.size() != expected.size()) {
    return false;
  }
  for (std::size_t index = 0; index < devices.size(); ++index) {
    if (devices[index] != expected[index]) {
      return false;
    }
  }
  return true;
}

/** @brief A Compute Module tries its eMMC, an SD card, then USB, unless it started from USB. */
void TestComputeModules() {
  constexpr Device kOwnFirst[] = {Device::EmbeddedMmc, Device::SdCard, Device::UsbDrive};
  constexpr Device kUsbFirst[] = {Device::UsbDrive, Device::EmbeddedMmc, Device::SdCard};
  for (const prvsly_board board : kComputeModules) {
    for (const std::optional<std::uint32_t> mode : kOwnStorageFirstModes) {
      Check(Equal(DevicesToTry(board, mode), kOwnFirst), kName,
            "a Compute Module not started from USB tries the eMMC, the SD card, then USB");
    }
    Check(Equal(DevicesToTry(board, kBootModeUsbMsd), kUsbFirst), kName,
          "a Compute Module started from USB tries USB, the eMMC, then the SD card");
  }
}

/** @brief Every other board tries its SD card, then USB, unless it started from USB. */
void TestOtherBoards() {
  constexpr Device kOwnFirst[] = {Device::SdCard, Device::UsbDrive};
  constexpr Device kUsbFirst[] = {Device::UsbDrive, Device::SdCard};
  for (const prvsly_board board : kOtherBoards) {
    for (const std::optional<std::uint32_t> mode : kOwnStorageFirstModes) {
      Check(Equal(DevicesToTry(board, mode), kOwnFirst), kName,
            "a board not started from USB tries its SD card, then USB");
    }
    Check(Equal(DevicesToTry(board, kBootModeUsbMsd), kUsbFirst), kName,
          "a board started from USB tries USB, then its SD card");
  }
}

/** @brief A storage and the FatFs volume the test expects it to be. */
struct ExpectedVolume {
  /// The storage `VolumeOf()` is asked about; `Device::SdCard` until set.
  Device device{Device::SdCard};
  /// The volume it must answer; `nullptr` until set.
  const char *volume{nullptr};
  /// What the check reports when the answer differs; `nullptr` until set.
  const char *what{nullptr};
};

/// Every storage with its volume. The test walks this table in a loop, so
/// `VolumeOf()` runs at run time, where the coverage gate counts it, and not
/// only in the compiler's constant evaluation.
constexpr ExpectedVolume kExpectedVolumes[] = {
    {Device::SdCard, "SD", "the SD card is volume SD"},
    {Device::EmbeddedMmc, "SD", "the eMMC is volume SD"},
    {Device::UsbDrive, "USB", "the USB drive is volume USB"},
};

/** @brief The SD card and the eMMC are volume `SD`, the USB drive volume `USB`. */
void TestVolumes() {
  Check(std::strcmp(kSdVolume, "SD") == 0 && std::strcmp(kUsbVolume, "USB") == 0, kName,
        "the volumes are named SD and USB");
  for (const ExpectedVolume &expected : kExpectedVolumes) {
    Check(std::strcmp(VolumeOf(expected.device), expected.volume) == 0, kName, expected.what);
  }
}

/** @brief A storage and whether the test expects the kernel to grow its partition. */
struct ExpectedGrowth {
  /// The storage `GrowsPartition()` is asked about; `Device::SdCard` until set.
  Device device{Device::SdCard};
  /// Whether it must answer that the partition grows; `false` until set.
  bool grows{false};
  /// What the check reports when the answer differs; `nullptr` until set.
  const char *what{nullptr};
};

/// Every storage with whether its partition grows, walked at run time for the
/// coverage gate as `kExpectedVolumes` is.
constexpr ExpectedGrowth kExpectedGrowths[] = {
    {Device::SdCard, true, "the SD card's partition grows"},
    {Device::EmbeddedMmc, true, "the eMMC's partition grows"},
    {Device::UsbDrive, false, "a USB drive is never grown, its partition table untouched"},
};

/** @brief The kernel grows the partition on the SD card and the eMMC, and never on a USB drive. */
void TestGrowth() {
  for (const ExpectedGrowth &expected : kExpectedGrowths) {
    Check(GrowsPartition(expected.device) == expected.grows, kName, expected.what);
  }
}

}  // namespace

int main() {
  TestComputeModules();
  TestOtherBoards();
  TestVolumes();
  TestGrowth();
  return prvsly::test::Finish();
}
