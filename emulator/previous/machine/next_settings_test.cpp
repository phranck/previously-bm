//
// next_settings_test.cpp
//
// Tests the NeXT's settings as the Control Board writes them as it closes
// (emulator/previous/machine/next_settings.hpp), with the ROM rules of
// rom_settings.cpp on a card the test makes in a folder of its own and
// removes again: a machine chosen starts on the card's ROM of its kind, not
// on one another machine was given, and a ROM Choose ROM... chose goes into
// the setting of the machine's kind; the memory and the NeXTstation chosen,
// and the drives written as Previous's own dialogs write them.
//
// Previous's settings are its own CNF_PARAMS, which this test holds; what
// Previous and the rest of the emulator do when the settings are applied is
// left out (the stand-ins below), as the ROMs Previous's settings name are
// what is looked at.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/next/next_choices.hpp"
#include "core/testing/check.hpp"
#include "emulator/previous/machine/machine_internal.hpp"
#include "emulator/previous/machine/machine_rules.hpp"
#include "emulator/previous/machine/next_machine.h"
#include "emulator/previous/machine/next_settings.hpp"
#include "host/log.h"

#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <string_view>

#include <configuration.h>
#include <file.h>

/// Previous's settings, which Previous's configuration.c holds in the
/// emulator; the test's own here.
CNF_PARAMS ConfigureParams;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): Previous's one set, named by configuration.h

namespace {

using prvsly::test::Check;

constexpr const char *kName = "next settings";

/// The NeXT Computer's ROM's size: 64 KiB.
constexpr std::size_t kSmallRomBytes = std::size_t{64} * 1024U;
/// The other machines' ROMs' size: 128 KiB.
constexpr std::size_t kLargeRomBytes = std::size_t{128} * 1024U;
/// The folder on the card the ROMs are in.
constexpr std::string_view kRomsFolder = "roms";
/// The NeXT Computer's ROM, as Previous names it.
constexpr std::string_view k68030Rom = "Rev_1.0_v41.BIN";
/// The 68040 machines' ROM.
constexpr std::string_view k68040Rom = "Rev_2.5_v66.BIN";
/// The Turbos' ROM.
constexpr std::string_view kTurboRom = "Rev_3.3_v74.BIN";
/// The NeXTdimension's ROM.
constexpr std::string_view kDimensionRom = "ND_step1_v43.BIN";

/// The machines the test chooses, by their place in `kMachines`.
constexpr std::size_t kNextComputer = 0;
constexpr std::size_t kNextCubeTurbo = 2;           ///< As `kNextComputer`.
constexpr std::size_t kNextStation = 3;             ///< As `kNextComputer`.
constexpr std::size_t kNextStationTurboColor = 6;   ///< As `kNextComputer`.

/** @brief What the test's stand-ins saw. */
struct Seen {
  std::string root{};      ///< The card's root, a folder in the system's temporary folder; empty until `MakeCard()`.
  int applies = 0;         ///< How often the settings were applied (`prvsly_next_settings_apply()`); `0` at the start.
  int inserts = 0;         ///< How often a disk was put into the running NeXT (`SCSI_Insert`, `MO_Insert`, `Floppy_Insert`); `0` at the start.
  int ejects = 0;          ///< How often a disk was taken out of it (`SCSI_Eject`, `MO_Eject`, `Floppy_Eject`); `0` at the start.
  int scsi_ejected = -1;   ///< The SCSI target `SCSI_Eject` took a disk out of last; `-1`, none, at the start.
  bool floppy_refuses = false;  ///< Whether `Floppy_Insert` refuses the floppy, as one of a size the drive doesn't take; `false` at the start.
  std::string log{};       ///< Every line the log heard, each ending in a line feed; empty at the start.
  /// Previous's settings as a change of them began (`prvsly_next_settings_begin()`), which
  /// `RevertSettings()` puts back; all `0` at the start.
  CNF_PARAMS before{};
  bool next_runs = false;       ///< Whether the NeXT runs (`NextRuns()`); `false` at the start.
  bool needs_restart = false;   ///< Whether the change needs the NeXT started again (`SettingsNeedRestart()`); `false` at the start.
  bool held = false;            ///< Whether settings wait for the NeXT's next start (`HoldSettings()`); `false` at the start.
  int settings_starts = 0;      ///< How often the NeXT was asked to start with the held settings (`RequestSettingsStart()`); `0` at the start.
  int restarts = 0;             ///< How often the NeXT was asked to restart (`prvsly_next_request_restart()`); `0` at the start.
  int powers = 0;               ///< How often the Pi was asked to restart or switch off (`prvsly_next_request_power()`); `0` at the start.
  int power_off = -1;           ///< What the last of those asked for, `PRVSLY_POWER_OFF` or `PRVSLY_POWER_RESTART`; `-1`, none, at the start.
};

/// What the stand-ins saw.
Seen s_Seen;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one card and its counts, read by the stand-ins below

/**
 * @brief Writes a file of zeros on the card.
 * @param name Its path from the card's root.
 * @param bytes Its size.
 */
void WriteZeros(const std::filesystem::path &name, std::size_t bytes) {
  std::ofstream file{std::filesystem::path{s_Seen.root} / name, std::ios::binary};
  const std::string zeros(bytes, '\0');
  file.write(zeros.data(), static_cast<std::streamsize>(zeros.size()));
}

/**
 * @brief Makes the card: a roms folder with a ROM of each kind.
 * @return `true` once it is there.
 */
bool MakeCard() {
  std::string pattern = (std::filesystem::temp_directory_path() / "prvsly-next-settings-XXXXXX").string();
  if (mkdtemp(pattern.data()) == nullptr) {
    return false;
  }
  s_Seen.root = pattern;
  std::filesystem::create_directories(std::filesystem::path{s_Seen.root} / kRomsFolder);
  WriteZeros(std::filesystem::path{kRomsFolder} / k68030Rom, kSmallRomBytes);
  WriteZeros(std::filesystem::path{kRomsFolder} / k68040Rom, kLargeRomBytes);
  WriteZeros(std::filesystem::path{kRomsFolder} / kTurboRom, kLargeRomBytes);
  WriteZeros(std::filesystem::path{kRomsFolder} / kDimensionRom, kLargeRomBytes);
  return true;
}

/**
 * @brief A ROM's path on the card, as Previous's settings hold it.
 * @param rom The ROM's file name.
 * @return The card's root, the roms folder and the name.
 */
std::string RomPath(std::string_view rom) { return (std::filesystem::path{s_Seen.root} / kRomsFolder / rom).string(); }

/**
 * @brief Puts a path into one of Previous's settings.
 * @param setting The setting, as `ConfigureParams` holds it.
 * @param path The path, shorter than the setting.
 */
void SetPath(std::span<char> setting, std::string_view path) {
  std::ranges::fill(setting, '\0');
  std::ranges::copy(path, setting.begin());
}

/**
 * @brief A file's name, from one of Previous's settings.
 * @param setting The setting, a path.
 * @return What follows its last `/`.
 */
std::string FileNameOf(std::span<const char> setting) {
  const std::string path{setting.data()};
  return path.substr(path.rfind('/') + 1);
}

/**
 * @brief Closes the Control Board with the settings chosen, the menu having shown
 *        them as they stand now, and nothing more to do.
 * @param chosen The settings chosen.
 */
void Close(const prvsly::machine::NextSettings &chosen) {
  prvsly::machine::CloseWithSettings(chosen, prvsly::machine::ReadNextSettings(), prvsly::machine::AfterSettings::Nothing);
}

/**
 * @brief Sets the machine Previous runs, as the menu's machine shows it.
 * @param machine Its place in `kMachines`.
 */
void RunMachine(std::size_t machine) {
  const prvsly::next::Machine &running = prvsly::next::kMachines.at(machine);
  ConfigureParams.System.nMachineType = static_cast<MACHINETYPE>(running.model);
  ConfigureParams.System.bTurbo = running.turbo;
  ConfigureParams.System.bColor = running.color;
}

/**
 * @brief Closes the Control Board with a machine chosen in its Machine panel, the
 *        rest as it showed them.
 * @param machine The machine's place in `kMachines`.
 */
void ChooseMachine(std::size_t machine) {
  prvsly::machine::NextSettings chosen = prvsly::machine::ReadNextSettings();
  chosen.machine = machine;
  Close(chosen);
}

/** @brief A machine chosen starts on the card's ROM of its kind, whatever the settings named before. */
void TestMachineChange() {
  RunMachine(kNextStationTurboColor);
  // The Turbos' setting names the NeXT Computer's ROM, as a file another
  // machine was chosen into names it (`config_lines_test.cpp`).
  SetPath(ConfigureParams.Rom.szRom030FileName, RomPath(k68030Rom));
  SetPath(ConfigureParams.Rom.szRom040FileName, RomPath(k68040Rom));
  SetPath(ConfigureParams.Rom.szRomTurboFileName, RomPath(k68030Rom));
  ChooseMachine(kNextComputer);
  Check(FileNameOf(ConfigureParams.Rom.szRom030FileName) == k68030Rom, kName,
        "the NeXT Computer chosen in the Machine panel starts on Rev_1.0_v41.BIN");
  ChooseMachine(kNextCubeTurbo);
  Check(FileNameOf(ConfigureParams.Rom.szRomTurboFileName) == kTurboRom, kName,
        "the NeXTcube Turbo chosen next starts on Rev_3.3_v74.BIN, not on the ROM another machine was given");
  Check(FileNameOf(ConfigureParams.Rom.szRom040FileName) == k68040Rom && prvsly::machine::RomName() == kTurboRom, kName,
        "every kind names the card's ROM of its kind, and the machine's is the Turbos'");
  Check(s_Seen.applies == 2, kName, "each close of the menu applies the settings once");
  Check(prvsly::machine::TakeRomsToForget() && !prvsly::machine::TakeRomsToForget(), kName,
        "the machine chosen asks the next save once to take the ROM keys out of previous.cfg");
  ChooseMachine(kNextCubeTurbo);
  Check(!prvsly::machine::TakeRomsToForget() && FileNameOf(ConfigureParams.Rom.szRomTurboFileName) == kTurboRom, kName,
        "a close that keeps the machine forgets no ROM");
  prvsly::machine::ForgetRoms();
  prvsly::machine::SetRom(prvsly::RomKind::kTurbo, RomPath(k68040Rom));
  Check(!prvsly::machine::TakeRomsToForget() && prvsly::machine::RomOf(prvsly::RomKind::kTurbo) == RomPath(k68040Rom), kName,
        "a ROM set after the machine was chosen is named, and previous.cfg keeps its ROM keys");
}

/** @brief Choose ROM... writes the ROM chosen for the machine in use into its kind's setting, and nothing where it was cancelled. */
void TestRomChosen() {
  RunMachine(kNextStationTurboColor);
  SetPath(ConfigureParams.Rom.szRom030FileName, RomPath(k68030Rom));
  SetPath(ConfigureParams.Rom.szRom040FileName, RomPath(k68040Rom));
  SetPath(ConfigureParams.Rom.szRomTurboFileName, RomPath(kTurboRom));
  prvsly::machine::NextSettings chosen = prvsly::machine::ReadNextSettings();
  Check(chosen.rom.View().empty(), kName, "the settings as read name no ROM chosen");
  Close(chosen);
  Check(prvsly::machine::RomOf(prvsly::RomKind::kTurbo) == RomPath(kTurboRom) &&
            prvsly::machine::RomOf(prvsly::RomKind::k68040) == RomPath(k68040Rom),
        kName, "a close without a ROM chosen, as after Cancel, writes no ROM");
  static_cast<void>(chosen.rom.Set(RomPath(k68040Rom)));
  Close(chosen);
  Check(FileNameOf(ConfigureParams.Rom.szRomTurboFileName) == k68040Rom && FileNameOf(ConfigureParams.Rom.szRom040FileName) == k68040Rom &&
            FileNameOf(ConfigureParams.Rom.szRom030FileName) == k68030Rom,
        kName, "a ROM chosen for the NeXTstation Turbo Color goes into the Turbos' setting, szRomTurboFileName, and no other");
  chosen.machine = kNextComputer;
  static_cast<void>(chosen.rom.Set(RomPath(kTurboRom)));
  Close(chosen);
  Check(FileNameOf(ConfigureParams.Rom.szRom030FileName) == kTurboRom && !prvsly::machine::TakeRomsToForget(), kName,
        "a ROM chosen with a new machine goes into the new machine's setting, and previous.cfg keeps its ROM keys");
  Check(prvsly::machine::RomNameFor(kNextComputer) == kTurboRom && prvsly::machine::RomNameFor(kNextCubeTurbo) == kTurboRom &&
            prvsly::machine::RomNameFor(kNextStationTurboColor) == kTurboRom,
        kName, "the ROM a machine starts from: the running one's own, another one's the card's of its kind");
}

/** @brief The NeXTdimension switch, memory, ROM and console slot reach Previous and read back. */
void TestDimension() {
  ConfigureParams = CNF_PARAMS{};
  RunMachine(kNextComputer);
  SetPath(ConfigureParams.Dimension.board[0].szRomFileName, (std::filesystem::path{s_Seen.root} / kDimensionRom).string());
  prvsly_next_find_roms();
  Check(s_Seen.log.find("no NeXTdimension ROM") == std::string::npos, kName,
        "a cube without the board does not warn about its optional ROM");
  Check(prvsly::machine::DimensionRomName() == kDimensionRom, kName,
        "a setting whose old root path is absent names the ROM in roms/");
  prvsly::machine::NextSettings chosen = prvsly::machine::ReadNextSettings();
  Check(!chosen.dimension && !chosen.dimension_memory, kName, "a cube without the board reads its switch off and no standard memory layout");
  chosen.dimension = true;
  chosen.dimension_memory = 2;
  Close(chosen);
  Check(ConfigureParams.Dimension.board[0].bEnabled && ConfigureParams.Dimension.board[0].nMemoryBankSize[0] == 16 &&
            ConfigureParams.Dimension.board[0].nMemoryBankSize[1] == 16 && ConfigureParams.Dimension.board[0].nMemoryBankSize[2] == 0 &&
            ConfigureParams.Dimension.nConsoleSlot == 2 && ConfigureParams.Screen.nSingleModeSlot == 2,
        kName, "the board is enabled in slot 2 with 32 MB in two banks, and the console follows it");
  Check(prvsly::machine::RomOf(prvsly::RomKind::kDimension) == RomPath(kDimensionRom), kName,
        "enabling the board without a ROM choice replaces its absent old root path with the ROM in roms/");
  chosen = prvsly::machine::ReadNextSettings();
  static_cast<void>(chosen.dimension_rom.Set(RomPath(kDimensionRom)));
  Close(chosen);
  Check(prvsly::machine::RomOf(prvsly::RomKind::kDimension) == RomPath(kDimensionRom) &&
            prvsly::machine::DimensionRomName() == kDimensionRom,
        kName, "Choose ROM... writes the board's own szRomFileName, which its reading names");
  chosen = prvsly::machine::ReadNextSettings();
  Check(chosen.dimension && chosen.dimension_memory == 2, kName, "the switch and memory read back as chosen");
  chosen.dimension = false;
  Close(chosen);
  Check(!ConfigureParams.Dimension.board[0].bEnabled && ConfigureParams.Dimension.nConsoleSlot == 0 &&
            ConfigureParams.Screen.nSingleModeSlot == 0 && ConfigureParams.Dimension.board[0].nMemoryBankSize[0] == 16,
        kName, "switching the board off returns the console to the CPU board and keeps its memory choice");
  chosen = prvsly::machine::ReadNextSettings();
  chosen.machine = kNextStation;
  chosen.dimension = true;
  Close(chosen);
  Check(!ConfigureParams.Dimension.board[0].bEnabled && ConfigureParams.Dimension.nConsoleSlot == 0, kName,
        "a NeXTstation cannot enable the board even if a caller asks for one");
}

/// The drives the test writes, by their place in `Drives`.
constexpr std::size_t kHardDiskTarget = 0;
constexpr std::size_t kCdTarget = 1;        ///< As `kHardDiskTarget`.
constexpr std::size_t kEmptyTarget = 2;     ///< As `kHardDiskTarget`.
constexpr std::size_t kOpticalDrive = 7;    ///< The first optical drive, as `kHardDiskTarget`.
constexpr std::size_t kFloppyDrive = 9;     ///< The floppy drive, as `kHardDiskTarget`.

/**
 * @brief A drive with a disk image in it.
 * @param device Its kind, for a SCSI target; none for the others.
 * @param image The image's path.
 * @return The drive, connected, the disk in it.
 */
prvsly::machine::DriveSettings DriveWith(prvsly::next::ScsiDevice device, std::string_view image) {
  prvsly::machine::DriveSettings drive{.device = device, .connected = true, .inserted = true};
  static_cast<void>(drive.image.Set(image));
  return drive;
}

/**
 * @brief Closes the menu with the drives changed and the rest as it showed them.
 * @param change What the menu did to the drives.
 */
template <typename Change>
void WriteDrives(Change change) {
  prvsly::machine::NextSettings chosen = prvsly::machine::ReadNextSettings();
  change(chosen.drives);
  Close(chosen);
}

/** @brief The memory and the NeXTstation chosen in the Machine panel reach Previous's settings. */
void TestMachineAndMemory() {
  ConfigureParams = CNF_PARAMS{};
  RunMachine(kNextStationTurboColor);
  prvsly::machine::NextSettings chosen = prvsly::machine::ReadNextSettings();
  chosen.memory = 0;
  Close(chosen);
  const prvsly::next::Banks &smallest = prvsly::next::MemoryOf(prvsly::next::kMachines.at(kNextStationTurboColor)).front();
  Check(std::ranges::equal(ConfigureParams.Memory.nMemoryBankSize, smallest), kName, "the memory chosen lies in the machine's banks as Previous lays it out");
  chosen = prvsly::machine::ReadNextSettings();
  chosen.machine = kNextStation;
  Close(chosen);
  Check(ConfigureParams.System.nMachineType == NEXT_STATION && !ConfigureParams.System.bTurbo && !ConfigureParams.System.bColor &&
            prvsly::machine::ReadNextSettings().machine == kNextStation,
        kName, "the NeXTstation chosen is Previous's NeXTstation, without the Turbo and the Color");
}

/**
 * @brief Closes the Control Board with another machine chosen and the rest as it
 *        showed them.
 * @param after What the menu closes with.
 */
void CloseWithMachine(prvsly::machine::AfterSettings after) {
  prvsly::machine::NextSettings chosen = prvsly::machine::ReadNextSettings();
  chosen.machine = chosen.machine == kNextComputer ? kNextStation : kNextComputer;
  prvsly::machine::CloseWithSettings(chosen, prvsly::machine::ReadNextSettings(), after);
}

/** @brief A change that needs the NeXT started again waits while it runs, and each way to close asks for its own next step. */
void TestHeldWhileTheNextRuns() {
  ConfigureParams = CNF_PARAMS{};
  s_Seen = Seen{.root = s_Seen.root, .next_runs = true, .needs_restart = true};
  CloseWithMachine(prvsly::machine::AfterSettings::Nothing);
  Check(s_Seen.held && s_Seen.applies == 0 && s_Seen.settings_starts == 1, kName,
        "a new machine while the NeXT runs waits for its next start, which the menu asks for, and nothing is applied");
  CloseWithMachine(prvsly::machine::AfterSettings::RestartNext);
  Check(s_Seen.restarts == 1 && s_Seen.settings_starts == 1, kName, "Restart NeXT asks for the NeXT's one restart");
  CloseWithMachine(prvsly::machine::AfterSettings::RestartPi);
  Check(s_Seen.powers == 1 && s_Seen.power_off == PRVSLY_POWER_RESTART, kName, "Restart Previously asks the Pi to restart");
  CloseWithMachine(prvsly::machine::AfterSettings::PowerOffPi);
  Check(s_Seen.powers == 2 && s_Seen.power_off == PRVSLY_POWER_OFF, kName, "Power Off asks the Pi to switch off");
  s_Seen.next_runs = false;
  CloseWithMachine(prvsly::machine::AfterSettings::Nothing);
  Check(s_Seen.applies == 1 && s_Seen.settings_starts == 1, kName,
        "where the NeXT doesn't run, a change that needs it started is applied, which starts it");
  const int powers = s_Seen.powers;
  prvsly::machine::NextSettings same = prvsly::machine::ReadNextSettings();
  prvsly::machine::CloseWithSettings(same, same, prvsly::machine::AfterSettings::PowerOffPi);
  Check(s_Seen.applies == 1 && s_Seen.powers == powers + 1, kName, "settings left as shown write nothing, and the close still asks for its step");
}

/** @brief The Disks panel's drives reach Previous's settings and the running NeXT as Previous's own dialogs take them. */
void TestDrives() {
  ConfigureParams = CNF_PARAMS{};
  s_Seen = Seen{.root = s_Seen.root};
  WriteDrives([](prvsly::machine::Drives &drives) {
    drives.at(kHardDiskTarget) = DriveWith(prvsly::next::ScsiDevice::HardDisk, "disks/nextstep.dd");
    drives.at(kCdTarget) = DriveWith(prvsly::next::ScsiDevice::CdRom, "disks/developer.iso");
    drives.at(kOpticalDrive) = DriveWith(prvsly::next::ScsiDevice::None, "disks/work.od");
  });
  const prvsly::machine::NextSettings read = prvsly::machine::ReadNextSettings();
  Check(read.drives.at(kHardDiskTarget).inserted && read.drives.at(kHardDiskTarget).image.View() == "disks/nextstep.dd" &&
            read.drives.at(kCdTarget).device == prvsly::next::ScsiDevice::CdRom && read.drives.at(kOpticalDrive).connected,
        kName, "each disk is in its drive, and is read back as it was put in");
  Check(s_Seen.inserts == 2, kName, "a CD-ROM and an optical disk go into the running NeXT at once, a hard disk as it restarts");
  WriteDrives([](prvsly::machine::Drives &drives) {
    drives.at(kHardDiskTarget).inserted = false;
    drives.at(kCdTarget).inserted = false;
    drives.at(kOpticalDrive).connected = false;
  });
  const prvsly::machine::NextSettings ejected = prvsly::machine::ReadNextSettings();
  Check(s_Seen.ejects == 1 && s_Seen.scsi_ejected == static_cast<int>(kCdTarget) && ejected.drives.at(kHardDiskTarget).device == prvsly::next::ScsiDevice::None &&
            !ejected.drives.at(kCdTarget).inserted && ejected.drives.at(kCdTarget).device == prvsly::next::ScsiDevice::CdRom,
        kName, "the CD comes out of the running NeXT at once, and a hard disk without its disk is no drive");
  Check(!ejected.drives.at(kOpticalDrive).inserted && ejected.drives.at(kOpticalDrive).image.View().empty(), kName,
        "an optical drive not connected holds no disk");
  WriteDrives([](prvsly::machine::Drives &drives) {
    drives.at(kEmptyTarget) = DriveWith(prvsly::next::ScsiDevice::None, "disks/other.dd");
    drives.at(kEmptyTarget).write_protected = true;
  });
  Check(!prvsly::machine::ReadNextSettings().drives.at(kEmptyTarget).inserted && !ConfigureParams.SCSI.target[kEmptyTarget].bWriteProtected,
        kName, "a SCSI target of no kind holds no disk and no write protection");
  s_Seen.floppy_refuses = true;
  WriteDrives([](prvsly::machine::Drives &drives) { drives.at(kFloppyDrive) = DriveWith(prvsly::next::ScsiDevice::None, "disks/big.fd"); });
  Check(!prvsly::machine::ReadNextSettings().drives.at(kFloppyDrive).inserted &&
            s_Seen.log.find("Control Board: disks/big.fd is not a disk this drive takes") != std::string::npos,
        kName, "a floppy the drive doesn't take is left out, and the log says so");
  s_Seen.floppy_refuses = false;
  WriteDrives([](prvsly::machine::Drives &drives) { drives.at(kFloppyDrive) = DriveWith(prvsly::next::ScsiDevice::None, "disks/blank1440.fd"); });
  Check(prvsly::machine::ReadNextSettings().drives.at(kFloppyDrive).image.View() == "disks/blank1440.fd", kName, "one it takes goes in");
}

/** @brief A blank floppy goes in at once only when its drive was already connected. */
void TestBlankFloppyConnectionRestart() {
  ConfigureParams = CNF_PARAMS{};
  ConfigureParams.Floppy.drive[0].bDriveConnected = true;
  s_Seen = Seen{.root = s_Seen.root, .next_runs = true};
  WriteDrives([](prvsly::machine::Drives &drives) { drives.at(kFloppyDrive) = DriveWith(prvsly::next::ScsiDevice::None, "disks/blank1440.fd"); });
  Check(s_Seen.inserts == 1 && s_Seen.applies == 1 && s_Seen.settings_starts == 0 && !s_Seen.held, kName,
        "a blank floppy goes into an already connected drive at once without a restart");
  ConfigureParams = CNF_PARAMS{};
  s_Seen = Seen{.root = s_Seen.root, .next_runs = true, .needs_restart = true};
  WriteDrives([](prvsly::machine::Drives &drives) { drives.at(kFloppyDrive) = DriveWith(prvsly::next::ScsiDevice::None, "disks/blank1440.fd"); });
  Check(s_Seen.held && s_Seen.applies == 0 && s_Seen.settings_starts == 1 && s_Seen.inserts == 0, kName,
        "connecting a disconnected drive for its blank floppy holds the insertion for a graceful restart");
}

}  // namespace

// The stand-ins for what the settings call outside this test's sources.

extern "C" {

void Configuration_SetSystemDefaults(void) {}

bool File_Exists(const char *pszFileName) {
  struct stat status {};
  return stat(pszFileName, &status) == 0 && S_ISREG(status.st_mode);
}

void SCSI_Insert(std::uint8_t target) {
  static_cast<void>(target);
  ++s_Seen.inserts;
}
void SCSI_Eject(std::uint8_t target) {
  s_Seen.scsi_ejected = target;
  ++s_Seen.ejects;
}
void MO_Insert(int disk) {
  static_cast<void>(disk);
  ++s_Seen.inserts;
}
void MO_Eject(int disk) {
  static_cast<void>(disk);
  ++s_Seen.ejects;
}
int Floppy_Insert(int drive) {
  static_cast<void>(drive);
  ++s_Seen.inserts;
  return s_Seen.floppy_refuses ? 1 : 0;
}
void Floppy_Eject(int drive) {
  static_cast<void>(drive);
  ++s_Seen.ejects;
}

const char *prvsly_next_card_root() { return s_Seen.root.c_str(); }

void prvsly_next_card_path(char *path, unsigned size, const char *folder, const char *name) {
  const std::span<char> out{path, size};
  if (prvsly::CardPath(prvsly_next_card_root(), folder, name, out) == 0) {
    out.front() = '\0';
  }
}

void prvsly_next_settings_begin() { s_Seen.before = ConfigureParams; }

void prvsly_next_settings_apply(int force_reset) {
  static_cast<void>(force_reset);
  ++s_Seen.applies;
}

void prvsly_log(const char *message) { s_Seen.log += std::string(message) + "\n"; }

void prvsly_next_request_restart() { ++s_Seen.restarts; }

void prvsly_next_request_power(int power_off) {
  ++s_Seen.powers;
  s_Seen.power_off = power_off;
}

}  // extern "C"

void prvsly::machine::NoteSettingsChanged() {}

// Whether the NeXT runs and whether a change needs it started again are the
// test's to say (`Seen`); by default it doesn't run and none does, so each
// close writes the settings twice and puts them into effect at once, the
// disks into the running NeXT too.
bool prvsly::machine::NextRuns() { return s_Seen.next_runs; }
bool prvsly::machine::SettingsNeedRestart() { return s_Seen.needs_restart; }
bool prvsly::machine::TakeHeldSettings() {
  const bool held = s_Seen.held;
  s_Seen.held = false;
  return held;
}
void prvsly::machine::HoldSettings() { s_Seen.held = true; }
void prvsly::machine::RevertSettings() { ConfigureParams = s_Seen.before; }
CNF_PARAMS &prvsly::machine::NextStartSettings() { return ConfigureParams; }
void prvsly::machine::RequestSettingsStart() { ++s_Seen.settings_starts; }

int main() {
  if (!MakeCard()) {
    Check(false, kName, "the test's card is made");
    return prvsly::test::Finish();
  }
  TestMachineChange();
  TestRomChosen();
  TestDimension();
  TestMachineAndMemory();
  TestHeldWhileTheNextRuns();
  TestDrives();
  TestBlankFloppyConnectionRestart();
  std::error_code ignored;
  std::filesystem::remove_all(s_Seen.root, ignored);
  return prvsly::test::Finish();
}
