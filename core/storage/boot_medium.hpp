/**
 * @file boot_medium.hpp
 * @brief Identity of the mounted card, published before secondary cores start.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_STORAGE_BOOT_MEDIUM_HPP_
#define PRVSLY_CORE_STORAGE_BOOT_MEDIUM_HPP_

#include <optional>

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

/// Empty on desktop and until a mount succeeds. SD and eMMC share a volume name.
inline std::optional<Device> mounted_device;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): boot-only publication before secondary cores start

}  // namespace prvsly::card

#endif  // PRVSLY_CORE_STORAGE_BOOT_MEDIUM_HPP_
