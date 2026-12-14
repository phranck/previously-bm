/**
 * @file card_growth.hpp
 * @brief Grows the card's partition to the card on the Pi, through Circle's block device of the card.
 *
 * `Kernel::OpenCard()` in `boards/raspberry-pi/kernel/pi_kernel.cpp` calls it for the SD card once it
 * opens, and never for a USB drive (`GrowsPartition()` in `card_devices.hpp`), before FatFs mounts it, on core 0 while
 * the Pi starts, when nothing else reads or writes the card. The growing itself is `GrowCardPartition()` in
 * `core/storage/card_partition.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_STORAGE_CARD_GROWTH_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_STORAGE_CARD_GROWTH_HPP_

#include "core/storage/card_partition.hpp"

#include <circle/device.h>

namespace prvsly::card {

/**
 * @brief Grows the partition on a storage of the card to the storage's end, where it is the release's layout.
 * @param device Circle's block device of the whole SD card, `emmc1`, not yet mounted by FatFs.
 * @return What `GrowCardPartition()` did.
 */
CardGrowthReport GrowPartition(CDevice &device);

/// Bind the mounted eMMC for the lifetime of the kernel.
/// @param device Circle device that supplied the mounted start volume.
void OpenEmmc(CDevice &device);

}  // namespace prvsly::card

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_STORAGE_CARD_GROWTH_HPP_
