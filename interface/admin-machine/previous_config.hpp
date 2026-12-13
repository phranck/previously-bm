/**
 * @file previous_config.hpp
 * @brief `previous.cfg`, the emulator's own configuration: told which machine
 *        it holds, and a machine written into it.
 *
 * The admin reads the file and replaces it; this reads the settings
 * `ParseConfig()` made of its text and answers the text to write, through
 * `core/settings/config_text.hpp`. Reading knows what the keys mean, because the
 * file says `nMachineType = 1` and a person wants to be told `NeXTcube`.
 * Writing changes only the keys of a settled machine and passes every other
 * line through as it stands, because Previous keeps two hundred lines here
 * and the admin understands fifty of them.
 *
 * Pure, so `previous_config_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_MACHINE_PREVIOUS_CONFIG_HPP_
#define PRVSLY_INTERFACE_ADMIN_MACHINE_PREVIOUS_CONFIG_HPP_

#include "core/settings/config_text.hpp"
#include "interface/admin-machine/machine_catalogue.hpp"
#include "interface/admin-machine/machine_settings.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace prvsly::admin {

/// The section of the SCSI targets, where the disk the machine boots is named: `"HardDisk"`.
inline constexpr std::string_view kHardDiskSection = "HardDisk";

/** @brief What the running machine is set to, as the status answer says it. */
struct FileDescription {
  MachineDescription machine{};       ///< The machine the file describes, as `Describe()` reads it; the default description by default.
  std::optional<std::string> disk{};  ///< `DiskBooted()`; none by default.
};

/**
 * @brief What a file says the machine is, and which disk it boots.
 * @param file The file as `ParseConfig()` read it.
 * @return The description.
 */
[[nodiscard]] FileDescription DescribeFile(const Settings &file);

/**
 * @brief The name of the disk the machine boots, without its folder.
 *
 * The machine boots the first of the `kScsiTargets` slots of
 * `kHardDiskSection` whose `bDiskInserted` flag is true.
 *
 * @param file The file as `ParseConfig()` read it.
 * @return What follows the last `/` of that slot's `szImageName`, which is
 *         empty for a name ending in `/`; `std::nullopt` where no slot is
 *         inserted or the first inserted one names no image.
 */
[[nodiscard]] std::optional<std::string> DiskBooted(const Settings &file);

/**
 * @brief Which of some machines a file holds exactly.
 *
 * A file holds a machine where it has every key of `SettingsOf()` with the
 * same value, blanks around it aside. Asked against a whole list rather than
 * against the type the file names, because a Nitro differs from its plain
 * twin by its clock alone, and the file has no setting for a Nitro.
 *
 * @param file The file as `ParseConfig()` read it.
 * @param machines The machines, in the order they are asked: the catalogue's
 *        first, then the saved ones, so the eleven win.
 * @return The place in @p machines of the first the file holds, or
 *         `std::nullopt` where it holds none of them: a machine somebody put
 *         together, which is no error.
 */
[[nodiscard]] std::optional<std::size_t> MatchFile(const Settings &file, std::span<const SettledMachine> machines);

/**
 * @brief Writes a machine into a configuration, leaving everything else
 *        exactly as it stood.
 *
 * The one place the admin changes `previous.cfg`'s text. It writes
 * `WrittenFor()` the machine through `ApplySettings()`, which says how the
 * lines are written, and then takes every ROM out (`ForgetRoms()`), as the
 * Python admin's `change.py` does, so the machine starts on the ROM of its
 * kind rather than on one another machine was given. The emulator keeps the
 * machine, ROMs taken out and all, through its own saves (`KeptChanges()`).
 *
 * @param text The configuration's text, any bytes.
 * @param machine The settled machine.
 * @return The new text, which the admin puts in the file's place, and how
 *         many lines changed, those of the ROMs that went included.
 */
[[nodiscard]] AppliedConfig ApplySettled(std::string_view text, const SettledMachine &machine);

/**
 * @brief Writes the disk the machine starts from into a configuration,
 *        leaving everything else exactly as it stood.
 *
 * The disk becomes the hard disk of SCSI target `next::kStartTarget`, put in,
 * and the machine starts from SCSI Disk (`next::BootDevice::ScsiDisk`), as the
 * Cockpit sets them when SCSI Disk 0 gets a disk and Start From is SCSI Disk.
 * A card image of a release holds a configuration written this way
 * (`scripts/build/card_image.py`), so its NeXT starts its system at once.
 *
 * @param text The configuration's text, any bytes.
 * @param disk The disk's path as Previous's settings hold it, from the card's
 *        root, such as `/disks/nextstep-3.3.dd`.
 * @return The new text, and how many lines changed.
 */
[[nodiscard]] AppliedConfig ApplyStartDisk(std::string_view text, std::string_view disk);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_MACHINE_PREVIOUS_CONFIG_HPP_
