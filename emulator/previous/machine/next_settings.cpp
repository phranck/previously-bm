/**
 * @file next_settings.cpp
 * @brief The NeXT's settings the F12 menu shows and changes: see
 *        `next_settings.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/previous/machine/next_settings.hpp"

#include "core/memory/span_at.hpp"
#include "core/next/next_choices.hpp"
#include "core/next/next_folder.hpp"
#include "core/text/copy_text.hpp"
#include "core/text/text_line.hpp"
#include "emulator/previous/machine/next_machine.h"
#include "host/log.h"

#include <algorithm>
#include <cstdint>
#include <span>

#include <configuration.h>
// Previous's headers here declare C functions without saying so.
extern "C" {
#include <floppy.h>
#include <mo.h>
#include <scsi.h>
}

namespace prvsly::machine {

namespace {

// The menu's start devices stand for Previous's own, in its order.
static_assert(static_cast<int>(next::BootDevice::RomMonitor) == BOOT_ROM &&
                  static_cast<int>(next::BootDevice::ScsiDisk) == BOOT_SCSI &&
                  static_cast<int>(next::BootDevice::Network) == BOOT_ETHERNET &&
                  static_cast<int>(next::BootDevice::OpticalDisk) == BOOT_MO &&
                  static_cast<int>(next::BootDevice::FloppyDisk) == BOOT_FLOPPY,
              "next::BootDevice follows Previous's BOOT_DEVICE");
// The menu's drives are Previous's, and a SCSI target's kinds its own.
static_assert(next::kScsiTargets == ESP_MAX_DEVS && next::kOpticalDrives == MO_MAX_DRIVES &&
                  next::kFloppyDrives <= FLP_MAX_DRIVES,
              "next::kDrives counts Previous's drives");
static_assert(static_cast<int>(next::ScsiDevice::None) == SD_NONE &&
                  static_cast<int>(next::ScsiDevice::HardDisk) == SD_HARDDISK &&
                  static_cast<int>(next::ScsiDevice::CdRom) == SD_CD &&
                  static_cast<int>(next::ScsiDevice::Floppy) == SD_FLOPPY,
              "next::ScsiDevice follows Previous's SCSI_DEVTYPE");

// The menu's image paths fit the settings' buffers for them.
static_assert(next::kCardPathBytes <= sizeof(SCSIDISK::szImageName) && next::kCardPathBytes <= sizeof(MODISK::szImageName) &&
                  next::kCardPathBytes <= sizeof(FLPDISK::szImageName),
              "a path on the card fits Previous's szImageName");

/// The first optical drive's place in `Drives`: after the SCSI targets.
constexpr std::size_t kFirstOptical = next::kScsiTargets;
/// The floppy drive's place in `Drives`: after the optical drives.
constexpr std::size_t kFirstFloppy = kFirstOptical + next::kOpticalDrives;

/**
 * @brief A file's name without its folder.
 * @param path A path as Previous's settings hold it, up to its first NUL or
 *        the end of its buffer.
 * @return The part after its last `next::kPathSeparator`; the whole path without one.
 */
std::string_view FileName(std::span<const char> path) {
  const std::string_view whole{path.begin(), std::ranges::find(path, '\0')};
  const std::size_t slash = whole.rfind(next::kPathSeparator);
  return slash == std::string_view::npos ? whole : whole.substr(slash + 1);
}

/**
 * @brief A board as Previous names it.
 * @param model The board.
 * @return Previous's machine type.
 */
MACHINETYPE TypeOf(next::Model model) {
  switch (model) {
    case next::Model::Cube040:
      return NEXT_CUBE040;
    case next::Model::Station:
      return NEXT_STATION;
    case next::Model::Cube030:
      break;
  }
  return NEXT_CUBE030;
}

/**
 * @brief A board as `core/next` names it.
 * @param type Previous's machine type.
 * @return The board; the NeXT Computer's for a type Previous doesn't have.
 */
next::Model ModelOf(MACHINETYPE type) {
  switch (type) {
    case NEXT_CUBE040:
      return next::Model::Cube040;
    case NEXT_STATION:
      return next::Model::Station;
    default:
      return next::Model::Cube030;
  }
}

/**
 * @brief The memory's four banks as Previous holds them.
 * @return Them.
 */
next::Banks BanksNow() {
  next::Banks banks{};
  std::ranges::copy(std::span{ConfigureParams.Memory.nMemoryBankSize}, banks.begin());
  return banks;
}

/**
 * @brief One of Previous's drives as the menu shows it.
 * @param disk The drive's settings: a SCSI target's (`SCSIDISK`), an
 *        optical drive's (`MODISK`) or a floppy drive's (`FLPDISK`).
 * @return Its kind for a SCSI target, none for one Previous doesn't know;
 *         its connection for the others; whether a disk is in it, its image
 *         where the path fits, and its write protection.
 */
template <typename Disk>
DriveSettings DriveOf(const Disk &disk) {
  DriveSettings drive{.inserted = disk.bDiskInserted, .write_protected = disk.bWriteProtected};
  if (disk.bDiskInserted) {
    static_cast<void>(drive.image.Set(std::string_view{static_cast<const char *>(disk.szImageName)}));
  }
  if constexpr (requires { disk.nDeviceType; }) {
    const auto type = static_cast<int>(disk.nDeviceType);
    drive.device = type >= SD_NONE && type < NUM_SD ? static_cast<next::ScsiDevice>(type) : next::ScsiDevice::None;
  } else {
    drive.connected = disk.bDriveConnected;
  }
  return drive;
}

/**
 * @brief Takes the disk out of one of Previous's drives' settings, as its own
 *        dialogs do.
 * @param disk The drive's settings, any of the three kinds.
 */
template <typename Disk>
void Empty(Disk &disk) {
  disk.bDiskInserted = false;
  std::span{disk.szImageName}.front() = '\0';
}

/**
 * @brief Puts a disk image into one of Previous's drives' settings.
 * @param disk The drive's settings, any of the three kinds.
 * @param image The image, which fits `szImageName` (`next::kCardPathBytes`).
 */
template <typename Disk>
void Fill(Disk &disk, const next::ImagePath &image) {
  CopyText(image.View(), std::span{disk.szImageName});
  disk.bDiskInserted = true;
}

/**
 * @brief Writes one drive where the menu changed it.
 *
 * A disk no longer in it, or another in its place, is taken out of the
 * settings and, but for a hard disk, out of the running NeXT at once
 * (`eject`); a hard disk's goes as the NeXT restarts, which the new settings
 * ask for (`Change_DoNeedReset` in `change.c`). A disk put in is set, and
 * but for a hard disk put into the running NeXT at once (`insert`), as
 * Previous's own dialogs do (`dlgSCSI.c`, `dlgOpticalDisk.c`,
 * `dlgFloppy.c`); one `insert` refuses is taken out of the settings again.
 * The drive then holds no disk and no write protection where it is of no
 * kind or not connected, and a hard disk without a disk becomes of no kind,
 * as Previous's own dialogs leave them.
 *
 * @param disk The drive's settings in `ConfigureParams`, any of the three
 *        kinds.
 * @param chosen What the menu chose for it.
 * @param eject Takes the disk out of the running NeXT: `SCSI_Eject`,
 *        `MO_Eject` or `Floppy_Eject` for the drive.
 * @param insert Puts the disk set into the running NeXT: `SCSI_Insert`,
 *        `MO_Insert` or `Floppy_Insert` for the drive.
 * @return `true` once the drive is as the menu chose it; `false` where
 *         @p insert refused the disk.
 */
template <typename Disk, typename Eject, typename Insert>
bool WriteDrive(Disk &disk, const DriveSettings &chosen, Eject eject, Insert insert) {
  const DriveSettings now = DriveOf(disk);
  if (chosen == now) {
    return true;
  }
  if (now.inserted && (!chosen.inserted || !(chosen.image == now.image))) {
    Empty(disk);
    if (now.device != next::ScsiDevice::HardDisk) {
      eject();
    }
  }
  const bool puts_in = chosen.inserted && !disk.bDiskInserted && !chosen.image.View().empty();
  if (puts_in) {
    Fill(disk, chosen.image);
  }
  disk.bWriteProtected = chosen.write_protected;
  bool holds = false;
  if constexpr (requires { disk.nDeviceType; }) {
    const bool empty_hard_disk = chosen.device == next::ScsiDevice::HardDisk && !disk.bDiskInserted;
    disk.nDeviceType = empty_hard_disk ? SD_NONE : static_cast<SCSI_DEVTYPE>(chosen.device);
    holds = disk.nDeviceType != SD_NONE;
  } else {
    disk.bDriveConnected = chosen.connected;
    holds = disk.bDriveConnected;
  }
  if (!holds) {
    Empty(disk);
    disk.bWriteProtected = false;
    return true;
  }
  if (puts_in && chosen.device != next::ScsiDevice::HardDisk && !insert()) {
    Empty(disk);
    disk.bWriteProtected = false;
    return false;
  }
  return true;
}

/**
 * @brief The drives as Previous holds them.
 * @return Them, in the Disks panel's order.
 */
Drives DrivesNow() {
  Drives drives{};
  const std::span<DriveSettings> all{drives};
  std::ranges::transform(std::span{ConfigureParams.SCSI.target}, all.begin(), DriveOf<SCSIDISK>);
  std::ranges::transform(std::span{ConfigureParams.MO.drive}, all.subspan(kFirstOptical).begin(), DriveOf<MODISK>);
  std::ranges::transform(std::span{ConfigureParams.Floppy.drive}.first<next::kFloppyDrives>(),
                         all.subspan(kFirstFloppy).begin(), DriveOf<FLPDISK>);
  return drives;
}

/**
 * @brief Writes the drives where the menu changed them (`WriteDrive()`).
 *
 * The log hears of a disk the NeXT refused (`"F12 menu: "`, the path and
 * `" is not a disk this drive takes"`).
 *
 * @param drives What the menu chose for each.
 */
void WriteDrives(const Drives &drives) {
  const std::span<const DriveSettings> all{drives};
  const auto refused = [](const DriveSettings &chosen) {
    TextLine line;
    line << "F12 menu: " << chosen.image.View() << " is not a disk this drive takes";
    prvsly_log(line.CString());
  };
  for (std::size_t target = 0; target < next::kScsiTargets; ++target) {
    const auto id = static_cast<std::uint8_t>(target);
    if (!WriteDrive(
            At(std::span{ConfigureParams.SCSI.target}, target), At(all, target), [id] { SCSI_Eject(id); },
            [id] {
              SCSI_Insert(id);
              return true;
            })) {
      refused(At(all, target));
    }
  }
  for (std::size_t drive = 0; drive < next::kOpticalDrives; ++drive) {
    const auto id = static_cast<int>(drive);
    if (!WriteDrive(
            At(std::span{ConfigureParams.MO.drive}, drive), At(all, kFirstOptical + drive), [id] { MO_Eject(id); },
            [id] {
              MO_Insert(id);
              return true;
            })) {
      refused(At(all, kFirstOptical + drive));
    }
  }
  for (std::size_t drive = 0; drive < next::kFloppyDrives; ++drive) {
    const auto id = static_cast<int>(drive);
    // Floppy_Insert answers nonzero for an image of a size the drive doesn't take.
    if (!WriteDrive(
            At(std::span{ConfigureParams.Floppy.drive}, drive), At(all, kFirstFloppy + drive), [id] { Floppy_Eject(id); },
            [id] { return Floppy_Insert(id) == 0; })) {
      refused(At(all, kFirstFloppy + drive));
    }
  }
}

}  // namespace

NextSettings ReadNextSettings() {
  const CNF_SYSTEM &system = ConfigureParams.System;
  const CNF_BOOT &boot = ConfigureParams.Boot;
  const std::size_t machine = next::MachineOf(ModelOf(system.nMachineType), system.bTurbo, system.bColor).value_or(0);
  return {.machine = machine,
          .memory = next::MemorySizeOf(At(std::span{next::kMachines}, machine), BanksNow()),
          .mouse_speed = next::MouseSpeedOf(ConfigureParams.Mouse.fLinScale),
          .swap_command_alternate = ConfigureParams.Keyboard.bSwapCmdAlt,
          .ethernet_connected = ConfigureParams.Ethernet.bEthernetConnected,
          .variable_speed = system.bRealtime,
          .start_from = next::StartDeviceOf(static_cast<next::BootDevice>(boot.nBootDevice)),
          .tests = {.memory_test = boot.bEnableDRAMTest,
                    .extended_diagnostics = boot.bExtendedPot,
                    .power_on_test = boot.bEnablePot,
                    .show_display = boot.bVisible,
                    .sound_out_test = boot.bEnableSoundTest,
                    .loop_until_key = boot.bLoopPot,
                    .scsi_tests = boot.bEnableSCSITest,
                    .verbose = boot.bVerbose},
          .drives = DrivesNow()};
}

void WriteNextSettings(const NextSettings &settings) {
  prvsly_next_settings_begin();
  if (settings.machine < next::kMachines.size() && settings.machine != ReadNextSettings().machine) {
    const next::Machine &machine = At(std::span{next::kMachines}, settings.machine);
    ConfigureParams.System.nMachineType = TypeOf(machine.model);
    ConfigureParams.System.bTurbo = machine.turbo;
    ConfigureParams.System.bColor = machine.color;
    Configuration_SetSystemDefaults();
    prvsly_next_find_roms();
  }
  const next::Machine &machine = At(std::span{next::kMachines}, ReadNextSettings().machine);
  const std::span<const next::Banks> sizes = next::MemoryOf(machine);
  if (settings.memory && *settings.memory < sizes.size()) {
    std::ranges::copy(At(sizes, *settings.memory), std::span{ConfigureParams.Memory.nMemoryBankSize}.begin());
  }
  if (settings.mouse_speed < next::kMouseSpeeds.size()) {
    ConfigureParams.Mouse.fLinScale = At(std::span{next::kMouseSpeeds}, settings.mouse_speed).scale;
  }
  ConfigureParams.Keyboard.bSwapCmdAlt = settings.swap_command_alternate;
  ConfigureParams.Ethernet.bEthernetConnected = settings.ethernet_connected;
  ConfigureParams.System.bRealtime = settings.variable_speed;
  CNF_BOOT &boot = ConfigureParams.Boot;
  if (settings.start_from < next::kStartDevices.size()) {
    boot.nBootDevice = static_cast<BOOT_DEVICE>(At(std::span{next::kStartDevices}, settings.start_from).device);
  }
  boot.bEnableDRAMTest = settings.tests.memory_test;
  boot.bExtendedPot = settings.tests.extended_diagnostics;
  boot.bEnablePot = settings.tests.power_on_test;
  boot.bVisible = settings.tests.show_display;
  boot.bEnableSoundTest = settings.tests.sound_out_test;
  boot.bLoopPot = settings.tests.loop_until_key;
  boot.bEnableSCSITest = settings.tests.scsi_tests;
  boot.bVerbose = settings.tests.verbose;
  WriteDrives(settings.drives);
  // Previous's dialog's way: Change_CopyChangedParamsToConfiguration works
  // out which change needs the NeXT restarted, and none forces it.
  prvsly_next_settings_apply(0);
}

std::string_view RomName() {
  const CNF_SYSTEM &system = ConfigureParams.System;
  const CNF_ROM &rom = ConfigureParams.Rom;
  return FileName(system.nMachineType == NEXT_CUBE030 ? std::span<const char>{rom.szRom030FileName}
                  : system.bTurbo                    ? std::span<const char>{rom.szRomTurboFileName}
                                                     : std::span<const char>{rom.szRom040FileName});
}

}  // namespace prvsly::machine
