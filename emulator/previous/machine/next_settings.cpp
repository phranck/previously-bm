/**
 * @file next_settings.cpp
 * @brief The NeXT's settings the Control Board shows and changes: see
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
#include "emulator/previous/machine/machine_internal.hpp"
#include "emulator/previous/machine/machine_rules.hpp"
#include "emulator/previous/machine/next_machine.h"
#include "host/log.h"

#include <algorithm>
#include <cstdint>
#include <span>

#include <configuration.h>
// Previous's headers here declare C functions without saying so.
extern "C" {
#include <file.h>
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
 * @brief The machine a set of Previous's settings describes.
 * @param params The settings.
 * @return Its place in `next::kMachines`; the NeXT Computer's, `0`, for
 *         settings that describe none of them.
 */
std::size_t MachineIn(const CNF_PARAMS &params) {
  const CNF_SYSTEM &system = params.System;
  return next::MachineOf(ModelOf(system.nMachineType), system.bTurbo, system.bColor).value_or(0);
}

/**
 * @brief The memory's four banks as a set of Previous's settings holds them.
 * @param params The settings.
 * @return Them.
 */
next::Banks BanksOf(const CNF_PARAMS &params) {
  next::Banks banks{};
  std::ranges::copy(std::span{params.Memory.nMemoryBankSize}, banks.begin());
  return banks;
}

/// The NeXTdimension memory choices, 4, 16, 32 and 64 MB, in Previous's four
/// banks, as its own NeXTdimension dialog lays them out (`dlgDimension.c`).
constexpr std::array<next::Banks, 4> kDimensionMemory{{{4, 0, 0, 0}, {16, 0, 0, 0}, {16, 16, 0, 0}, {16, 16, 16, 16}}};

/**
 * @brief The NeXTdimension's memory choice in a set of Previous's settings.
 * @param params The settings.
 * @return Its place in `kDimensionMemory`, or none for banks laid out otherwise.
 */
std::optional<std::size_t> DimensionMemoryOf(const CNF_PARAMS &params) {
  next::Banks banks{};
  std::ranges::copy(std::span{params.Dimension.board[0].nMemoryBankSize}, banks.begin());
  const auto found = std::ranges::find(kDimensionMemory, banks);
  return found == kDimensionMemory.end() ? std::nullopt : std::optional<std::size_t>{static_cast<std::size_t>(found - kDimensionMemory.begin())};
}

/**
 * @brief The slot the console is drawn from: the first NeXTdimension's, or
 *        the CPU board's without one.
 * @param params The settings.
 * @return `2`, `4` or `6` for the first enabled board, `0` for none.
 */
int ConsoleSlotOf(const CNF_PARAMS &params) {
  for (std::size_t board = 0; board < std::size(params.Dimension.board); ++board) {
    if (At(std::span{params.Dimension.board}, board).bEnabled) {
      return static_cast<int>((board + 1) * 2);
    }
  }
  return 0;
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
 * @brief The drives as a set of Previous's settings holds them.
 * @param params The settings.
 * @return Them, in the Disks panel's order.
 */
Drives DrivesOf(const CNF_PARAMS &params) {
  Drives drives{};
  const std::span<DriveSettings> all{drives};
  std::ranges::transform(std::span{params.SCSI.target}, all.begin(), DriveOf<SCSIDISK>);
  std::ranges::transform(std::span{params.MO.drive}, all.subspan(next::kFirstOpticalDrive).begin(), DriveOf<MODISK>);
  std::ranges::transform(std::span{params.Floppy.drive}.first<next::kFloppyDrives>(), all.subspan(next::kFirstFloppyDrive).begin(),
                         DriveOf<FLPDISK>);
  return drives;
}

/** @brief Whether writing the drives reaches the running NeXT. */
enum class DriveWrite : std::uint8_t {
  /// The settings alone: no disk is taken out of the running NeXT or put
  /// into it, as for settings that wait for its next start; the default.
  SettingsOnly,
  /// The settings and the running NeXT: a CD-ROM, an optical disk or a
  /// floppy is taken out of it and put into it at once.
  Running,
};

/**
 * @brief Writes the drives where the menu changed them (`WriteDrive()`).
 *
 * The log hears of a floppy the NeXT refused (`"Control Board: "`, the path and
 * `" is not a disk this drive takes"`), the only disk `insert` refuses, which
 * only a write that reaches the running NeXT finds out.
 *
 * @param drives What the menu chose for each.
 * @param reach Whether the running NeXT takes the disks out and in, or only
 *        the settings change.
 */
void WriteDrives(const Drives &drives, DriveWrite reach) {
  const bool running = reach == DriveWrite::Running;
  const std::span<const DriveSettings> all{drives};
  const auto refused = [](const DriveSettings &chosen) {
    TextLine line;
    line << "Control Board: " << chosen.image.View() << " is not a disk this drive takes";
    prvsly_log(line.CString());
  };
  // SCSI_Insert and MO_Insert take every disk, so a SCSI target and an
  // optical drive always end as the menu chose them.
  for (std::size_t target = 0; target < next::kScsiTargets; ++target) {
    const auto id = static_cast<std::uint8_t>(target);
    static_cast<void>(WriteDrive(
            At(std::span{ConfigureParams.SCSI.target}, target), At(all, target),
            [id, running] {
              if (running) {
                SCSI_Eject(id);
              }
            },
            [id, running] {
              if (running) {
                SCSI_Insert(id);
              }
              return true;
            }));
  }
  for (std::size_t drive = 0; drive < next::kOpticalDrives; ++drive) {
    const auto id = static_cast<int>(drive);
    static_cast<void>(WriteDrive(
            At(std::span{ConfigureParams.MO.drive}, drive), At(all, next::kFirstOpticalDrive + drive),
            [id, running] {
              if (running) {
                MO_Eject(id);
              }
            },
            [id, running] {
              if (running) {
                MO_Insert(id);
              }
              return true;
            }));
  }
  for (std::size_t drive = 0; drive < next::kFloppyDrives; ++drive) {
    const auto id = static_cast<int>(drive);
    // Floppy_Insert answers nonzero for an image of a size the drive doesn't take.
    if (!WriteDrive(
            At(std::span{ConfigureParams.Floppy.drive}, drive), At(all, next::kFirstFloppyDrive + drive),
            [id, running] {
              if (running) {
                Floppy_Eject(id);
              }
            },
            [id, running] { return !running || Floppy_Insert(id) == 0; })) {
      refused(At(all, next::kFirstFloppyDrive + drive));
    }
  }
}

/**
 * @brief A set of Previous's settings as the menu shows them.
 * @param params The settings.
 * @return Them in the menu's terms.
 */
NextSettings SettingsOf(const CNF_PARAMS &params) {
  const CNF_SYSTEM &system = params.System;
  const CNF_BOOT &boot = params.Boot;
  const std::size_t machine = MachineIn(params);
  return {.machine = machine,
          .memory = next::MemorySizeOf(At(std::span{next::kMachines}, machine), BanksOf(params)),
          .dimension = params.Dimension.board[0].bEnabled && At(std::span{next::kMachines}, machine).model != next::Model::Station,
          .dimension_memory = DimensionMemoryOf(params),
          .mouse_speed = next::MouseSpeedOf(params.Mouse.fLinScale),
          .swap_command_alternate = params.Keyboard.bSwapCmdAlt,
          .ethernet_connected = params.Ethernet.bEthernetConnected,
          .variable_speed = system.bRealtime,
          .cpu_clock = next::CpuClockOf(At(std::span{next::kMachines}, machine), system.nCpuFreq),
          .start_from = next::StartDeviceOf(static_cast<next::BootDevice>(boot.nBootDevice)),
          .tests = {.memory_test = boot.bEnableDRAMTest,
                    .extended_diagnostics = boot.bExtendedPot,
                    .power_on_test = boot.bEnablePot,
                    .show_display = boot.bVisible,
                    .sound_out_test = boot.bEnableSoundTest,
                    .loop_until_key = boot.bLoopPot,
                    .scsi_tests = boot.bEnableSCSITest,
                    .verbose = boot.bVerbose},
          .drives = DrivesOf(params)};
}

/**
 * @brief Writes the menu's settings into Previous's (`ConfigureParams`),
 *        without putting them into effect.
 *
 * A new machine first takes Previous's defaults for it, with the largest
 * memory it takes, and forgets every ROM (`ForgetRoms()`), so it starts on
 * the card's ROM of its kind; the memory chosen then replaces that where the
 * machine takes it. A ROM chosen then goes into the setting of the machine's
 * kind (`SetRom()`).
 *
 * A drive is written only where it changed (`WriteDrive()`). Where @p reach
 * says so, one whose disk is no longer in it has it ejected: a CD-ROM, an
 * optical disk or a floppy at once, as Previous's own dialogs eject it, and a
 * hard disk as the NeXT restarts. One that has another disk has it put in as
 * those dialogs put it in: a CD-ROM, an optical disk or a floppy at once, a
 * hard disk as the NeXT restarts. A floppy image of a size the drive doesn't
 * take is left out and the log says so. The drive is then left as those
 * dialogs leave it: a SCSI target of no kind, or an optical or floppy drive
 * not connected, holds no disk and no write protection, and a hard disk
 * without a disk becomes no drive, as Previous ignores it.
 *
 * @param settings The settings; a memory or a machine out of range leaves
 *        that setting as it is. A disk is taken out where `inserted` is off,
 *        and put in where `inserted` is on with another `image` than the
 *        drive holds, the one in it taken out first.
 * @param reach Whether the running NeXT takes the disks out and in, or only
 *        the settings change.
 */
void ComposeNextSettings(const NextSettings &settings, DriveWrite reach) {
  if (settings.machine < next::kMachines.size() && settings.machine != MachineIn(ConfigureParams)) {
    const next::Machine &machine = At(std::span{next::kMachines}, settings.machine);
    ConfigureParams.System.nMachineType = TypeOf(machine.model);
    ConfigureParams.System.bTurbo = machine.turbo;
    ConfigureParams.System.bColor = machine.color;
    Configuration_SetSystemDefaults();
    ForgetRoms();
  }
  const next::Machine &machine = At(std::span{next::kMachines}, MachineIn(ConfigureParams));
  const std::span<const next::Banks> sizes = next::MemoryOf(machine);
  if (settings.memory && *settings.memory < sizes.size()) {
    std::ranges::copy(At(sizes, *settings.memory), std::span{ConfigureParams.Memory.nMemoryBankSize}.begin());
  }
  NDBOARD &dimension = ConfigureParams.Dimension.board[0];
  dimension.bEnabled = settings.dimension && machine.model != next::Model::Station;
  if (settings.dimension_memory && *settings.dimension_memory < kDimensionMemory.size()) {
    std::ranges::copy(At(std::span{kDimensionMemory}, *settings.dimension_memory), std::span{dimension.nMemoryBankSize}.begin());
  }
  ConfigureParams.Dimension.nConsoleSlot = ConsoleSlotOf(ConfigureParams);
  ConfigureParams.Screen.nSingleModeSlot = ConfigureParams.Dimension.nConsoleSlot;
  if (settings.mouse_speed < next::kMouseSpeeds.size()) {
    ConfigureParams.Mouse.fLinScale = At(std::span{next::kMouseSpeeds}, settings.mouse_speed).scale;
  }
  ConfigureParams.Keyboard.bSwapCmdAlt = settings.swap_command_alternate;
  ConfigureParams.Ethernet.bEthernetConnected = settings.ethernet_connected;
  ConfigureParams.System.bRealtime = settings.variable_speed;
  if (settings.cpu_clock) {
    ConfigureParams.System.nCpuFreq = next::MegahertzAt(machine, *settings.cpu_clock);
  }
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
  WriteDrives(settings.drives, reach);
  if (!settings.rom.View().empty()) {
    SetRom(RomKindOf(machine), settings.rom.View());
  }
  if (dimension.bEnabled && settings.dimension_rom.View().empty()) {
    const std::string configured{RomOf(RomKind::kDimension)};
    const std::string_view found = FoundRomOf(RomKind::kDimension);
    if (!File_Exists(configured.c_str()) && !found.empty()) {
      SetRom(RomKind::kDimension, found);
    }
  }
  if (!settings.dimension_rom.View().empty()) {
    SetRom(RomKind::kDimension, settings.dimension_rom.View());
  }
}

/** @brief What became of the settings the menu wrote (`WriteNextSettings()`). */
enum class SettingsWrite : std::uint8_t {
  /// They are in effect, the NeXT started again where one needed it and did
  /// not run; the default.
  Applied,
  /// They wait for the NeXT's next start (`HoldSettings()`), as one needs it
  /// started again while it runs.
  Held,
};

/** @brief Whether a start of the NeXT follows the settings the menu wrote (`WriteNextSettings()`). */
enum class StartFollows : std::uint8_t {
  No,   ///< Nothing starts the NeXT but what the settings need; the default.
  Yes,  ///< Restart NeXT starts it, in one reset (`StartNext()`).
};

/**
 * @brief Writes the menu's settings, on top of those held for the NeXT's
 *        next start where there are any, and puts them into effect where the
 *        NeXT is not started again for them.
 *
 * Settings that need the NeXT started again, such as another machine, are
 * never put into effect while it runs, nor where a start follows: they wait
 * for its next start, saved in `previous.cfg` (`HoldSettings()`), and so do
 * all of them that come with them, the drives' disks too. That start then
 * takes them in its one reset. Otherwise they are put into effect as
 * Previous's own dialog does, the disks taken out of the running NeXT and put
 * into it, and saved; where the NeXT doesn't run and no start follows, a
 * change that needs it started starts it, as a key would
 * (`prvsly_next_settings_apply()`).
 *
 * @param settings The settings (`ComposeNextSettings()`).
 * @param start Whether Restart NeXT starts the NeXT after them.
 * @return `SettingsWrite::Held` where they wait for the NeXT's next start,
 *         `SettingsWrite::Applied` where they are in effect.
 */
SettingsWrite WriteNextSettings(const NextSettings &settings, StartFollows start) {
  prvsly_next_settings_begin();
  // Held settings are already ones that need the NeXT started again, and these go on top of them.
  const bool held_before = TakeHeldSettings();
  ComposeNextSettings(settings, DriveWrite::SettingsOnly);
  const bool restarts = held_before || SettingsNeedRestart();
  if (restarts && (NextRuns() || start == StartFollows::Yes)) {
    HoldSettings();
    return SettingsWrite::Held;
  }
  if (!restarts) {
    // Written again, as nothing starts the NeXT that would take the disks from the settings.
    RevertSettings();
    ComposeNextSettings(settings, DriveWrite::Running);
  }
  // Previous's dialog's way: Change_CopyChangedParamsToConfiguration works
  // out which change needs the NeXT restarted, and none forces it.
  prvsly_next_settings_apply(0);
  return SettingsWrite::Applied;
}

}  // namespace

NextSettings ReadNextSettings() { return SettingsOf(NextStartSettings()); }

void CloseWithSettings(const NextSettings &chosen, const NextSettings &shown, AfterSettings after) {
  const StartFollows start = after == AfterSettings::RestartNext ? StartFollows::Yes : StartFollows::No;
  const bool held = !(chosen == shown) && WriteNextSettings(chosen, start) == SettingsWrite::Held;
  switch (after) {
    case AfterSettings::RestartNext:
      // Its one reset starts the NeXT with the held settings (`StartNext()`).
      prvsly_next_request_restart();
      break;
    case AfterSettings::RestartPi:
      // NeXTSTEP shuts down first, and the Pi starts with the held settings from previous.cfg.
      prvsly_next_request_power(PRVSLY_POWER_RESTART);
      break;
    case AfterSettings::PowerOffPi:
      prvsly_next_request_power(PRVSLY_POWER_OFF);
      break;
    case AfterSettings::Nothing:
      if (held) {
        RequestSettingsStart();
      }
      break;
  }
}

void SetFirstStartMachine(std::string_view disk) {
  NextSettings settings = SettingsOf(ConfigureParams);
  settings.machine = next::MachineOf(next::Model::Station, false, false).value_or(settings.machine);
  settings.memory.reset();
  settings.cpu_clock.reset();
  settings.start_from = next::StartDeviceOf(next::BootDevice::ScsiDisk);
  DriveSettings &target = At(std::span{settings.drives}, next::kStartTarget);
  target = {.device = next::ScsiDevice::HardDisk};
  target.inserted = target.image.Set(disk);
  ComposeNextSettings(settings, DriveWrite::SettingsOnly);
}

std::string_view RomName() { return next::FileNameOf(RomOf(RomKindOf(At(std::span{next::kMachines}, MachineIn(ConfigureParams))))); }

std::string_view RomNameFor(std::size_t machine) {
  if (machine >= next::kMachines.size() || machine == MachineIn(ConfigureParams)) {
    return RomName();
  }
  return next::FileNameOf(FoundRomOf(RomKindOf(At(std::span{next::kMachines}, machine))));
}

std::string_view DimensionRomName() {
  const std::string_view configured = RomOf(RomKind::kDimension);
  if (!configured.empty() && File_Exists(std::string(configured).c_str())) {
    return next::FileNameOf(configured);
  }
  return next::FileNameOf(FoundRomOf(RomKind::kDimension));
}

}  // namespace prvsly::machine
