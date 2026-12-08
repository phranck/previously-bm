/**
 * @file card_devices.hpp
 * @brief Which storage the kernel tries for its card, in which order, and
 *        the FatFs volume each one is.
 *
 * The card is the medium the Pi started from: an SD card, a Compute Module's
 * eMMC, or a USB stick or SSD. The bootloader writes which one into the
 * device tree as `boot-mode` (`/chosen/bootloader`), and `Kernel::OpenCard()`
 * in `boards/raspberry-pi/kernel/pi_kernel.cpp` reads it and tries that
 * medium first. The others follow, so a Pi whose device tree says nothing
 * still finds its card.
 *
 * A Compute Module 4 or 5 starts from its eMMC, and a CM4 Lite from an SD
 * card on its carrier board. The board Circle reads tells a CM4 from a CM4
 * Lite by nothing, so the kernel tries the eMMC before the SD card. Circle's
 * `USE_EMBEDDED_MMC_CM` would choose the eMMC for every board at build time,
 * and does not work with the SD card of a Lite, so the choice is made here at
 * run time.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_STORAGE_CARD_DEVICES_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_STORAGE_CARD_DEVICES_HPP_

#include "host/system.h"

#include <array>
#include <cstdint>
#include <optional>
#include <span>

namespace prvsly::card {

/** @brief The storage the card's files can be on. */
enum class Device {
  /// The SD card in the board's own slot, or in a Lite's carrier board:
  /// Circle's `CEMMCDevice::SDCardOnBoard`, volume `kSdVolume`.
  SdCard,
  /// A Compute Module's eMMC: Circle's `CEMMCDevice::EmbeddedMMC`, volume
  /// `kSdVolume`, since Circle names it `emmc1` as it names the SD card.
  EmbeddedMmc,
  /// The first USB mass storage device, a stick or an SSD: Circle's
  /// `umsd1`, volume `kUsbVolume`. Circle's USB stack creates it, so the
  /// kernel starts USB before it looks for it.
  UsbDrive,
};

/// The bootloader's `boot-mode` for the SD card, or a Compute Module's eMMC:
/// `1`, `SD CARD` in the `BOOT_ORDER` table of the Raspberry Pi
/// documentation ("Raspberry Pi bootloader configuration").
inline constexpr std::uint32_t kBootModeSdCard = 0x1;
/// The bootloader's `boot-mode` for a USB stick or SSD on the board's USB
/// ports: `4`, `USB-MSD` in the same table. `DevicesToTry()` then tries the
/// USB drive first. Every other mode, `5` (`BCM-USB-MSD`, the USB 2
/// controller Circle does not drive on a Pi 4) among them, keeps the order
/// that starts with the board's own storage.
inline constexpr std::uint32_t kBootModeUsbMsd = 0x4;

/// FatFs's volume of the SD card and of a Compute Module's eMMC, as in
/// `"SD:/previously.cfg"`: `"SD"`, the first of `FF_VOLUME_STRS`, which
/// Circle's `addon/fatfs/diskio.cpp` maps to its device `emmc1`.
inline constexpr const char *kSdVolume = "SD";
/// FatFs's volume of the first USB drive: `"USB"`, which Circle's
/// `addon/fatfs/diskio.cpp` maps to its device `umsd1`.
inline constexpr const char *kUsbVolume = "USB";

/// What a Compute Module tries when it started from its eMMC or an SD card,
/// or the device tree does not say: the eMMC, an SD card for a Lite, then a
/// USB drive.
inline constexpr std::array<Device, 3> kComputeModuleDevices{Device::EmbeddedMmc, Device::SdCard, Device::UsbDrive};
/// What every other board tries when it started from its SD card, or the
/// device tree does not say: the SD card, then a USB drive.
inline constexpr std::array<Device, 2> kBoardDevices{Device::SdCard, Device::UsbDrive};
/// What a Compute Module tries when it started from USB: the USB drive, then
/// the eMMC and an SD card.
inline constexpr std::array<Device, 3> kComputeModuleUsbDevices{Device::UsbDrive, Device::EmbeddedMmc, Device::SdCard};
/// What every other board tries when it started from USB: the USB drive,
/// then the SD card.
inline constexpr std::array<Device, 2> kBoardUsbDevices{Device::UsbDrive, Device::SdCard};

/**
 * @brief The storage to try for the card, first to last.
 * @param board The board (`prvsly_which_board()`): `PRVSLY_BOARD_CM4` and
 *        `PRVSLY_BOARD_CM5` try the eMMC before an SD card; every other board
 *        tries its SD card alone of the two.
 * @param boot_mode The bootloader's `boot-mode` from the device tree;
 *        `std::nullopt` where the device tree has none. `kBootModeUsbMsd`
 *        puts the USB drive first; every other value, and none, puts it last.
 * @return `kComputeModuleUsbDevices` or `kBoardUsbDevices` after a start from
 *         USB; `kComputeModuleDevices` or `kBoardDevices` otherwise.
 */
constexpr std::span<const Device> DevicesToTry(prvsly_board board, std::optional<std::uint32_t> boot_mode) {
  const bool compute_module = board == PRVSLY_BOARD_CM4 || board == PRVSLY_BOARD_CM5;
  if (boot_mode == kBootModeUsbMsd) {
    return compute_module ? std::span<const Device>{kComputeModuleUsbDevices} : std::span<const Device>{kBoardUsbDevices};
  }
  return compute_module ? std::span<const Device>{kComputeModuleDevices} : std::span<const Device>{kBoardDevices};
}

/**
 * @brief The FatFs volume a storage is.
 * @param device The storage.
 * @return `kUsbVolume` for `Device::UsbDrive`; `kSdVolume` for the SD card
 *         and the eMMC.
 */
constexpr const char *VolumeOf(Device device) { return device == Device::UsbDrive ? kUsbVolume : kSdVolume; }

/**
 * @brief Whether the kernel grows the partition on a storage before it mounts
 *        it (`Kernel::GrowPartition()` in
 *        `boards/raspberry-pi/kernel/pi_kernel.cpp`).
 *
 * Raspberry Pi Imager writes the release's card image onto the board's own
 * storage, the SD card or a Compute Module's eMMC. A USB drive belongs to the
 * person using it, so the kernel reads and writes none of its sectors, its
 * partition table included.
 *
 * @param device The storage.
 * @return `true` for the SD card and the eMMC; `false` for the USB drive.
 */
constexpr bool GrowsPartition(Device device) { return device != Device::UsbDrive; }

}  // namespace prvsly::card

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_STORAGE_CARD_DEVICES_HPP_
