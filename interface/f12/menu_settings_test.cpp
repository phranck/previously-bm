//
// menu_settings_test.cpp
//
// Tests the F12 menu's values filled from the NeXT's settings and the
// settings they choose (interface/f12/menu_settings.hpp): every choice and
// switch shown and taken back, the memory a machine takes, banks laid out
// otherwise kept, a new machine's memory standing on its largest, the drive
// chosen shown and its changes and Eject taken into it, the machine the admin wrote into
// previous.cfg shown as the menu opens, and the Network panel: the connection
// and the time zone each way, what it shows of the settings and the Wi-Fi
// file, the networks a scan found in order, a network chosen from them,
// Wi-Fi written only with a network the Pi can join; the Administration
// panel's switches as the settings and the HTTP admin's start counter show
// them, and the web UI switched on setting that counter back to none; the Sound panel's
// outputs each way and what it says plays; the Cooling panel's fan mode and
// its three temperatures each way, On and Off kept apart; and what the menu
// closes with.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/f12/menu_settings.hpp"

#include "core/network/time_zone.hpp"
#include "core/network/wifi_config.hpp"
#include "core/network/wifi_scan.hpp"
#include "core/settings/settings.h"
#include "core/testing/check.hpp"
#include "host/networking.h"
#include "host/sound_output.h"
#include "interface/admin-frame/memory_starts_file.hpp"
#include "interface/admin-frame/start_guard.hpp"
#include "interface/admin-machine/machine_catalogue.hpp"
#include "interface/admin-machine/previous_config.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace {

namespace f12 = prvsly::f12;
using prvsly::machine::NextSettings;
using prvsly::test::Check;

constexpr const char *kName = "f12 menu settings";
/// The machines' places in `next::kMachines`.
constexpr std::size_t kCube = 1;
constexpr std::size_t kCubeTurbo = 2;      ///< As `kCube`.
constexpr std::size_t kStation = 3;        ///< As `kCube`.
constexpr std::size_t kStationColor = 5;   ///< As `kCube`.
constexpr std::size_t kStationTurboColor = 6;  ///< As `kCube`.
/// The largest memory, 128 MB, a Turbo's as the admin writes it: its place in `next::kMemorySizes`.
constexpr std::size_t kLargestMemory = 4;
/// The boards' places on the shelf, `next::kModels`.
constexpr std::size_t kComputerPlace = 0;
constexpr std::size_t kCubePlace = 1;     ///< As `kComputerPlace`.
constexpr std::size_t kStationPlace = 2;  ///< As `kComputerPlace`.
/// The models' places among the radio buttons, `next::kVariants`.
constexpr int kStandard = 0;
constexpr int kTurbo = 1;        ///< As `kStandard`.
constexpr int kColor = 2;        ///< As `kStandard`.
constexpr int kTurboColor = 3;   ///< As `kStandard`.

/// Settings with every value off its default.
constexpr NextSettings kSome{.machine = kCube,
                             .memory = 2,
                             .dimension = true,
                             .dimension_memory = 3,
                             .mouse_speed = 4,
                             .swap_command_alternate = true,
                             .ethernet_connected = true,
                             .variable_speed = true,
                             .cpu_clock = 3,
                             .start_from = 1,
                             .tests = {.memory_test = true, .loop_until_key = true, .verbose = true}};

void TestShown() {
  f12::MenuValues values;
  f12::ShowNextSettings(kSome, values);
  Check(values.Choice(f12::Setting::Machine) == static_cast<int>(kCube) && values.Choice(f12::Setting::Memory) == 2 &&
            values.Rows(f12::Setting::Memory) == 4 && values.Choice(f12::Setting::MouseSpeed) == 4 &&
            values.Choice(f12::Setting::StartFrom) == 1 && values.Choice(f12::Setting::CpuClock) == 3,
        kName, "the machine, its memory of the four sizes a cube takes, the mouse, the start device and the CPU clock");
  Check(values.Choice(f12::Setting::Model) == static_cast<int>(kCubePlace) && values.Choice(f12::Setting::Variant) == kStandard &&
            values.Rows(f12::Setting::Variant) == 2,
        kName, "the machine as its board on the shelf and its model, of the two a NeXTcube comes in");
  Check(values.On(f12::Setting::Dimension) && values.Choice(f12::Setting::DimensionMemory) == 3, kName,
        "the NeXTdimension and its 64 MB, the last of the board's four sizes");
  Check(values.On(f12::Setting::SwapCommandAlternate) && values.On(f12::Setting::EthernetConnected) &&
            values.On(f12::Setting::VariableSpeed) && values.On(f12::Setting::MemoryTest) && values.On(f12::Setting::LoopUntilKey) &&
            values.On(f12::Setting::Verbose) && !values.On(f12::Setting::ScsiTests),
        kName, "and every switch and test");
  Check(f12::ChosenNextSettings(values, kSome) == kSome, kName, "and the values unchanged choose the same settings");
}

void TestChosen() {
  f12::MenuValues values;
  f12::ShowNextSettings(kSome, values);
  values.SetOn(f12::Setting::ScsiTests, true);
  values.SetOn(f12::Setting::VariableSpeed, false);
  values.SetChoice(f12::Setting::StartFrom, 4);
  const NextSettings chosen = f12::ChosenNextSettings(values, kSome);
  Check(chosen.tests.scsi_tests && !chosen.variable_speed && chosen.start_from == 4 && chosen.memory == 2, kName,
        "a changed value is a changed setting, and the rest stay");
}

/**
 * @brief `previous.cfg` with a machine the admin wrote into it.
 * @param identifier The catalogue machine's identifier.
 * @return The text the admin's `ApplySettled()` makes of an empty file.
 */
std::string AdminWrote(std::string_view identifier) {
  namespace admin = prvsly::admin;
  return admin::ApplySettled("", admin::Settle(admin::FindMachine(identifier)->machine)).text;
}

void TestFileMachine() {
  const NextSettings shown = f12::FileMachine(kSome, AdminWrote("nextstation-turbo-color"));
  f12::MenuValues values;
  f12::ShowNextSettings(shown, values);
  Check(values.Choice(f12::Setting::Machine) == static_cast<int>(kStationTurboColor) &&
            values.Choice(f12::Setting::Model) == static_cast<int>(kStationPlace) && values.Choice(f12::Setting::Variant) == kTurboColor,
        kName, "the admin writes a machine while the NeXT runs, and the Machine panel opens on it");
  Check(shown.memory == kLargestMemory && shown.mouse_speed == kSome.mouse_speed && shown.start_from == kSome.start_from, kName,
        "with the file's memory, and the rest as Previous holds it");
  Check(f12::FileMachine(kSome, "") == kSome && f12::FileMachine(kSome, "a line before any header\n") == kSome &&
            f12::FileMachine(kSome, "[Boot]\nbVerbose = TRUE\n") == kSome,
        kName, "an empty file, one that does not read, and one without a machine leave the machine as Previous runs it");
  Check(f12::FileMachine(kSome, "[System]\nnMachineType = 1\nbColor = TRUE\n") == kSome, kName,
        "a machine none of the seven is, a Color cube, leaves it as well");
}

void Choose(f12::MenuValues &values, f12::Setting setting, int choice);

void TestDimension() {
  NextSettings shown{};
  f12::MenuValues values;
  f12::ShowNextSettings(shown, values);
  Check(!values.On(f12::Setting::Dimension) && values.Choice(f12::Setting::DimensionMemory) == 2 &&
            !f12::ChosenNextSettings(values, shown).dimension_memory,
        kName, "no NeXTdimension shows the switch off and 32 MB, whose untouched custom banks stay as they are");
  values.SetOn(f12::Setting::Dimension, true);
  values.SetChoice(f12::Setting::DimensionMemory, 0);
  NextSettings chosen = f12::ChosenNextSettings(values, shown);
  Check(chosen.dimension && chosen.dimension_memory == 0, kName, "the switch and the board's 4 MB choice reach its settings");
  Choose(values, f12::Setting::Model, static_cast<int>(kCubePlace));
  Check(!values.On(f12::Setting::Dimension), kName, "the other cube starts without a board of its own");
  values.SetOn(f12::Setting::Dimension, true);
  Choose(values, f12::Setting::Model, static_cast<int>(kStationPlace));
  Check(!values.On(f12::Setting::Dimension) && !f12::ChosenNextSettings(values, shown).dimension, kName,
        "a NeXTstation has no NeXTdimension switch and chooses no board");
  Choose(values, f12::Setting::Model, static_cast<int>(kComputerPlace));
  Check(values.On(f12::Setting::Dimension), kName, "each cube keeps its own switch while another board is chosen");
  Choose(values, f12::Setting::Model, static_cast<int>(kCubePlace));
  Check(values.On(f12::Setting::Dimension), kName, "the second cube's choice is kept too");
}

void TestCustomMemory() {
  NextSettings custom = kSome;
  custom.memory.reset();
  f12::MenuValues values;
  f12::ShowNextSettings(custom, values);
  Check(values.Choice(f12::Setting::Memory) == 3 && !f12::ChosenNextSettings(values, custom).memory, kName,
        "banks laid out otherwise show the largest size, and stay as they are while nothing changes them");
  values.SetChoice(f12::Setting::Memory, 1);
  Check(f12::ChosenNextSettings(values, custom).memory == 1, kName, "a size chosen replaces them");
}

void TestCpuClock() {
  NextSettings other = kSome;
  other.cpu_clock.reset();
  f12::MenuValues values;
  f12::ShowNextSettings(other, values);
  Check(values.Choice(f12::Setting::CpuClock) == f12::kNoChoice && !f12::ChosenNextSettings(values, other).cpu_clock, kName,
        "a clock that is none of the steps, as the admin's 33 MHz on a plain machine, chooses none and stays while nothing changes it");
  values.SetChoice(f12::Setting::CpuClock, 1);
  Check(f12::ChosenNextSettings(values, other).cpu_clock == 1, kName, "a step chosen replaces it");
  values.SetChoice(f12::Setting::CpuClock, static_cast<int>(prvsly::next::kOriginalCpuClock));
  Check(f12::ChosenNextSettings(values, other).cpu_clock == prvsly::next::kOriginalCpuClock, kName,
        "and Original chosen after it replaces it too");
  values.ClearChoice(f12::Setting::CpuClock);
  Choose(values, f12::Setting::Model, static_cast<int>(kStationPlace));
  Check(f12::ChosenNextSettings(values, other).cpu_clock == prvsly::next::kOriginalCpuClock, kName,
        "another machine takes its own clock");
}

/**
 * @brief Chooses a value as the menu's input does, and keeps the others
 *        consistent with it.
 * @param values The values.
 * @param setting The value.
 * @param choice Its choice.
 */
void Choose(f12::MenuValues &values, f12::Setting setting, int choice) {
  values.SetChoice(setting, choice);
  f12::FollowChange(setting, values);
}

void TestNewMachine() {
  f12::MenuValues values;
  f12::ShowNextSettings(kSome, values);
  Choose(values, f12::Setting::Model, static_cast<int>(kStationPlace));
  Check(values.Choice(f12::Setting::Machine) == static_cast<int>(kStation) && values.Rows(f12::Setting::Variant) == 4, kName,
        "the NeXTstation chosen on the shelf is the machine, in the model the cube was, and offers its four models");
  Choose(values, f12::Setting::Variant, kColor);
  Check(values.Choice(f12::Setting::Machine) == static_cast<int>(kStationColor) && values.Rows(f12::Setting::Memory) == 3 &&
            values.Choice(f12::Setting::Memory) == 2,
        kName, "a Color offers three sizes and stands on its largest");
  Choose(values, f12::Setting::Variant, kTurbo);
  Choose(values, f12::Setting::Model, static_cast<int>(kCubePlace));
  Check(values.Choice(f12::Setting::Machine) == static_cast<int>(kCubeTurbo) && values.Choice(f12::Setting::Variant) == kTurbo &&
            values.Rows(f12::Setting::Variant) == 2,
        kName, "a cube chosen keeps the Turbo, which it comes in too");
  Check(values.Rows(f12::Setting::Memory) == 5 && values.Choice(f12::Setting::Memory) == 4 &&
            f12::ChosenNextSettings(values, kSome).memory == 4 && f12::ChosenNextSettings(values, kSome).machine == kCubeTurbo,
        kName, "a Turbo five, and the new machine and its memory are chosen");
  Choose(values, f12::Setting::Model, static_cast<int>(kComputerPlace));
  Check(values.Choice(f12::Setting::Machine) == 0 && values.Choice(f12::Setting::Variant) == kStandard &&
            values.Rows(f12::Setting::Variant) == 1,
        kName, "the NeXT Computer, which comes in no Turbo, is chosen as its Standard");
  f12::FollowChange(f12::Setting::Verbose, values);
  Check(values.Choice(f12::Setting::Memory) == 3 && values.Choice(f12::Setting::Machine) == 0, kName,
        "another change leaves the machine and the memory");
  Check(f12::ChoosesMachine(f12::Setting::Model) && f12::ChoosesMachine(f12::Setting::Variant) &&
            !f12::ChoosesMachine(f12::Setting::Memory) && !f12::ChoosesMachine(f12::Setting::Machine),
        kName, "the board and its model choose the machine, and nothing else does");
}

/// The drives' places in the Disks panel's list.
constexpr std::size_t kCdTarget = 2;  ///< A SCSI target.
constexpr std::size_t kOptical = 7;   ///< The first optical drive.
/// The kinds' places in `next::kScsiKinds`.
constexpr int kHardDiskKind = 0;
constexpr int kCdRomKind = 1;  ///< As `kHardDiskKind`.
constexpr int kNoKind = 3;     ///< As `kHardDiskKind`.

/**
 * @brief Settings with a CD in a SCSI target and a disk in an optical drive.
 * @return Them: `kSome`, SCSI Disk 2 a CD-ROM with a write protected disk,
 *         the first optical drive connected with a disk.
 */
NextSettings WithDisks() {
  NextSettings settings = kSome;
  settings.drives[kCdTarget] = {.device = prvsly::next::ScsiDevice::CdRom, .inserted = true, .write_protected = true};
  settings.drives[kOptical] = {.connected = true, .inserted = true};
  return settings;
}

void TestDrives() {
  const NextSettings shown = WithDisks();
  prvsly::machine::Drives drives = shown.drives;
  f12::MenuValues values;
  values.SetChoice(f12::Setting::Drive, static_cast<int>(kCdTarget));
  f12::ShowNextSettings(shown, values);
  Check(values.Choice(f12::Setting::DriveKind) == kCdRomKind && values.On(f12::Setting::WriteProtected) &&
            !values.On(f12::Setting::DriveConnected),
        kName, "the drive chosen as the menu opens shows its kind and its write protection");
  Check(values.DiskInDrive(), kName, "and that it has a disk in it");
  values.SetChoice(f12::Setting::Drive, static_cast<int>(kOptical));
  f12::FollowDriveChange(f12::Setting::Drive, values, drives);
  Check(values.Choice(f12::Setting::DriveKind) == kNoKind && values.On(f12::Setting::DriveConnected) &&
            !values.On(f12::Setting::WriteProtected),
        kName, "another drive chosen shows its own: an optical drive, connected and of no kind");
  values.SetOn(f12::Setting::WriteProtected, true);
  f12::FollowDriveChange(f12::Setting::WriteProtected, values, drives);
  values.SetOn(f12::Setting::DriveConnected, false);
  f12::FollowDriveChange(f12::Setting::DriveConnected, values, drives);
  Check(drives[kOptical].write_protected && !drives[kOptical].connected && drives[kOptical].inserted &&
            drives[kCdTarget] == shown.drives[kCdTarget],
        kName, "a change is taken into the drive chosen alone");
  values.SetChoice(f12::Setting::Drive, static_cast<int>(kCdTarget));
  f12::FollowDriveChange(f12::Setting::Drive, values, drives);
  values.SetChoice(f12::Setting::DriveKind, kHardDiskKind);
  f12::FollowDriveChange(f12::Setting::DriveKind, values, drives);
  f12::EjectDisk(values, drives);
  Check(drives[kCdTarget].device == prvsly::next::ScsiDevice::HardDisk && !drives[kCdTarget].inserted &&
            drives[kCdTarget].write_protected,
        kName, "a kind chosen is taken, and Eject takes the disk out of the drive chosen and nothing else");
  Check(!values.DiskInDrive(), kName, "and the group shows the drive empty");
  values.SetChoice(f12::Setting::Drive, 0);
  f12::FollowDriveChange(f12::Setting::Drive, values, drives);
  Check(!values.DiskInDrive(), kName, "a drive with no disk shows none");
  const prvsly::machine::Drives before = drives;
  f12::FollowDriveChange(f12::Setting::Verbose, values, drives);
  Check(drives == before, kName, "a change of another value leaves the drives");
}

void TestInsert() {
  namespace next = prvsly::next;
  prvsly::machine::Drives drives{};
  f12::MenuValues values;
  f12::ShowNextSettings(NextSettings{}, values);
  Check(f12::InsertDisk(values, drives, "/sd/disks/nextstep/nextstep-3.3.img") && drives[0].inserted &&
            drives[0].image.View() == "/sd/disks/nextstep/nextstep-3.3.img" && drives[0].device == next::ScsiDevice::HardDisk &&
            values.Choice(f12::Setting::DriveKind) == kHardDiskKind,
        kName, "a hard disk image makes the first SCSI target a hard disk with the disk in it, shown in the group");
  Check(values.DiskInDrive(), kName, "and the group shows the disk in the drive");
  Check(values.Choice(f12::Setting::StartFrom) == static_cast<int>(next::StartDeviceOf(next::BootDevice::ScsiDisk)), kName,
        "and a NeXT that started from its ROM monitor starts from that disk");
  values.SetChoice(f12::Setting::StartFrom, static_cast<int>(next::StartDeviceOf(next::BootDevice::Network)));
  Check(f12::InsertDisk(values, drives, "/sd/disks/other.dd") && drives[0].image.View() == "/sd/disks/other.dd" &&
            values.Choice(f12::Setting::StartFrom) == static_cast<int>(next::StartDeviceOf(next::BootDevice::Network)),
        kName, "another image replaces it, and another start device is left");
  values.SetChoice(f12::Setting::StartFrom, 0);
  values.SetChoice(f12::Setting::Drive, 1);
  f12::FollowDriveChange(f12::Setting::Drive, values, drives);
  Check(f12::InsertDisk(values, drives, "/sd/disks/developer-3.3.iso") && drives[1].device == next::ScsiDevice::CdRom &&
            drives[1].inserted && values.Choice(f12::Setting::DriveKind) == kCdRomKind && values.Choice(f12::Setting::StartFrom) == 0,
        kName, "a CD-ROM image makes another target a CD-ROM, and the start device stays");
  Check(f12::InsertDisk(values, drives, "/sd/disks/nextstep.dd") && drives[1].device == next::ScsiDevice::CdRom, kName,
        "a target that has a kind keeps it");
  values.SetChoice(f12::Setting::Drive, static_cast<int>(kOptical));
  f12::FollowDriveChange(f12::Setting::Drive, values, drives);
  Check(f12::InsertDisk(values, drives, "/sd/disks/work.od") && drives[kOptical].inserted && drives[kOptical].connected &&
            drives[kOptical].device == next::ScsiDevice::None && values.On(f12::Setting::DriveConnected),
        kName, "an optical drive is connected by a disk put into it");
  const prvsly::machine::Drives before = drives;
  Check(!f12::InsertDisk(values, drives, "/sd/roms/Rev_2.5_v66.BIN") && !f12::InsertDisk(values, drives, "") && drives == before, kName,
        "a file no disk image goes by, and no path, change nothing");
  f12::EjectDisk(values, drives);
  Check(!drives[kOptical].inserted && drives[kOptical].image.View().empty() && drives[0].inserted, kName,
        "Eject takes the image out of the drive chosen alone");
  Check(!values.DiskInDrive(), kName, "and the group shows the drive empty");
}

/**
 * @brief The control that changes a value.
 * @param setting The value.
 * @return The control's options; none where no control changes it.
 */
std::span<const std::string_view> OptionsOf(f12::Setting setting) {
  for (const f12::Panel &panel : f12::Panels()) {
    for (const f12::Group &group : panel.groups) {
      for (const f12::Control &control : group.controls) {
        if (control.setting == setting && control.kind != f12::Kind::Reading) {
          return control.options;
        }
      }
    }
  }
  return {};
}

void TestPictureSize() {
  Check(f12::PictureSizeChoice(1.0) == 4 && f12::PictureSizeChoice(0.8) == 0 && f12::PictureSizeChoice(0.9) == 2 &&
            f12::PictureSizeChoice(0.83) == 1,
        kName, "a scale stands on the nearest picture size");
  Check(f12::PictureSizeChoice(0.0) == 4 && f12::PictureSizeChoice(1.5) == 4, kName,
        "a scale outside its range is the default, the largest");
  Check(f12::PictureSizeScale(0) == 0.8 && f12::PictureSizeScale(4) == 1.0 && f12::PictureSizeScale(9) == 1.0 &&
            f12::PictureSizeScale(-1) == 0.8,
        kName, "each step sets its scale, a step outside the nearer end's");
  const std::span<const std::string_view> sizes = OptionsOf(f12::Setting::PictureSize);
  bool same = sizes.size() == 5;
  for (std::size_t step = 0; step < sizes.size(); ++step) {
    const int percent = static_cast<int>(std::lround(f12::PictureSizeScale(static_cast<int>(step)) * 100.0));
    same = same && sizes[step] == std::to_string(percent) + " %";
  }
  Check(same, kName, "and the slider's words say the sizes the steps set");
}

void TestResolutionAndOutput() {
  Check(f12::ResolutionChoice("auto") == 0 && f12::ResolutionChoice("1920x1080") == 1 &&
            f12::ResolutionChoice("1280x720") == 2 && f12::ResolutionChoice("1024x768") == 3 &&
            f12::ResolutionChoice("3840x2160") == 0,
        kName, "each resolution its button, anything unknown automatic");
  Check(std::string_view{f12::ResolutionValue(1)} == PRVSLY_RESOLUTION_1080 &&
            std::string_view{f12::ResolutionValue(2)} == PRVSLY_RESOLUTION_720 &&
            std::string_view{f12::ResolutionValue(3)} == PRVSLY_RESOLUTION_768 &&
            std::string_view{f12::ResolutionValue(7)} == PRVSLY_RESOLUTION_AUTO,
        kName, "and each button its resolution, one outside automatic");
  Check(f12::OutputChoice("usb") == 1 && f12::OutputChoice("hdmi") == 2 && f12::OutputChoice("analog") == 3 &&
            f12::OutputChoice("headphones") == 3 && f12::OutputChoice("") == 0,
        kName, "each output its button in the mockup's order, both names of the headphone jack the last");
  Check(std::string_view{f12::OutputValue(1)} == PRVSLY_AUDIO_OUT_USB && std::string_view{f12::OutputValue(3)} == PRVSLY_AUDIO_OUT_ANALOG &&
            std::string_view{f12::OutputValue(-1)} == PRVSLY_AUDIO_OUT_AUTO,
        kName, "and the second button writes usb, the last analog, one outside automatic");
  bool round_trip = true;
  for (int button = 0; button < static_cast<int>(OptionsOf(f12::Setting::Output).size()); ++button) {
    round_trip = round_trip && f12::OutputChoice(f12::OutputValue(button)) == button;
  }
  Check(round_trip, kName, "every button's value chooses that button again");
  Check(OptionsOf(f12::Setting::Resolution).size() == 4 && OptionsOf(f12::Setting::Output).size() == 4, kName,
        "as many buttons as values");
}

void TestSoundPlaying() {
  Check(f12::SoundPlayingText(PRVSLY_PLAYS_USB, "NeXT SoundBox mini").View() == "NeXT SoundBox mini (USB)", kName,
        "a USB sound device playing shows its product name and that it is USB, as the mockup does");
  Check(f12::SoundPlayingText(PRVSLY_PLAYS_HDMI, "HDMI1").View() == "HDMI1" &&
            f12::SoundPlayingText(PRVSLY_PLAYS_HEADPHONE_JACK, "Headphone jack").View() == "Headphone jack",
        kName, "HDMI and the headphone jack show the name the kernel gives them");
  Check(f12::SoundPlayingText(PRVSLY_PLAYS_NOTHING, "").View() == "None" &&
            f12::SoundPlayingText(PRVSLY_PLAYS_NOTHING, "HDMI0").View() == "None",
        kName, "and nothing playing shows None, whatever name came with it");
}

void TestVolume() {
  Check(f12::VolumeChoice(80) == 8 && f12::VolumeChoice(85) == 9 && f12::VolumeChoice(84) == 8 && f12::VolumeChoice(0) == 0,
        kName, "a volume stands on the nearest step, half a step rounding up");
  Check(f12::VolumeChoice(-5) == 0 && f12::VolumeChoice(200) == 10, kName, "a volume outside the nearer end");
  Check(f12::VolumePercent(10) == 100 && f12::VolumePercent(3) == 30 && f12::VolumePercent(12) == 100, kName,
        "each step sets its volume");
  Check(OptionsOf(f12::Setting::Volume).size() == static_cast<std::size_t>(f12::VolumeChoice(100) + 1), kName,
        "and the slider has a step for each");
}

void TestBootScreenSeconds() {
  constexpr int kSteps = PRVSLY_BOOT_SCREEN_SECONDS_MAX - PRVSLY_BOOT_SCREEN_SECONDS_MIN + 1;
  Check(f12::BootScreenSecondsChoice(PRVSLY_BOOT_SCREEN_SECONDS_MIN) == 0 &&
            f12::BootScreenSecondsChoice(PRVSLY_BOOT_SCREEN_SECONDS_MAX) == kSteps - 1,
        kName, "the shortest stand is the slider's first step, the longest its last");
  Check(f12::BootScreenSecondsChoice(PRVSLY_BOOT_SCREEN_SECONDS_MAX + 1) ==
                f12::BootScreenSecondsChoice(PRVSLY_SETTING_BOOT_SCREEN_SECONDS_DEFAULT) &&
            f12::BootScreenSecondsChoice(0) == f12::BootScreenSecondsChoice(PRVSLY_SETTING_BOOT_SCREEN_SECONDS_DEFAULT),
        kName, "a setting outside the range stands on the default's step, as the boot screen takes it");
  bool round_trip = true;
  for (int seconds = PRVSLY_BOOT_SCREEN_SECONDS_MIN; seconds <= PRVSLY_BOOT_SCREEN_SECONDS_MAX; ++seconds) {
    round_trip = round_trip && f12::BootScreenSecondsValue(f12::BootScreenSecondsChoice(seconds)) == seconds;
  }
  Check(round_trip && f12::BootScreenSecondsValue(-1) == PRVSLY_BOOT_SCREEN_SECONDS_MIN &&
            f12::BootScreenSecondsValue(kSteps) == PRVSLY_BOOT_SCREEN_SECONDS_MAX,
        kName, "each step sets its seconds, a step outside the nearer end");
  Check(OptionsOf(f12::Setting::BootScreenSeconds).size() == static_cast<std::size_t>(kSteps), kName,
        "and the slider has a step for each second");
}

/** @brief The Cooling panel: the fan's mode and its three temperatures each way, and the switch-off temperature kept below the switch-on one. */
void TestFan() {
  using prvsly::FanMode;
  using prvsly::FanSetting;
  constexpr int kSteps = (PRVSLY_FAN_TEMP_MAX - PRVSLY_FAN_TEMP_MIN) / PRVSLY_FAN_TEMP_STEP + 1;
  Check(OptionsOf(f12::Setting::Fan).size() == 2 && OptionsOf(f12::Setting::FanTarget).size() == static_cast<std::size_t>(kSteps) &&
            OptionsOf(f12::Setting::FanOnTemp).size() == static_cast<std::size_t>(kSteps) &&
            OptionsOf(f12::Setting::FanOffTemp).size() == static_cast<std::size_t>(kSteps),
        kName, "a radio button for each mode and a step for each temperature on each slider");

  f12::MenuValues values;
  f12::ShowFanSetting({.mode = FanMode::OnOff, .target_c = 70, .on_c = 65, .off_c = 50}, values);
  Check(values.Choice(f12::Setting::Fan) == 1 && values.Choice(f12::Setting::FanTarget) == 6 &&
            values.Choice(f12::Setting::FanOnTemp) == 5 && values.Choice(f12::Setting::FanOffTemp) == 3,
        kName, "On/Off is the second button, and each temperature stands on its step: 70 the target's seventh, 65 On's sixth, 50 Off's fourth");
  Check(f12::ChosenFanSetting(values) == FanSetting{.mode = FanMode::OnOff, .target_c = 70, .on_c = 65, .off_c = 50}, kName,
        "and the values give the setting back");
  f12::ShowFanSetting({}, values);
  Check(values.Choice(f12::Setting::Fan) == 0 && f12::ChosenFanSetting(values) == FanSetting{}, kName,
        "the default, Hold Temperature at 55 C, is the first button and comes back as it went in");
  f12::ShowFanSetting({.target_c = 57, .on_c = 63, .off_c = 52}, values);
  Check(values.Choice(f12::Setting::FanTarget) == 3 && values.Choice(f12::Setting::FanOnTemp) == 5 &&
            values.Choice(f12::Setting::FanOffTemp) == 3,
        kName, "a temperature between steps stands on the nearest: 57 on 55, 63 on 65, 52 on 50");

  bool extremes = true;
  for (int step = 0; step < kSteps; ++step) {
    values.SetChoice(f12::Setting::FanTarget, step);
    extremes = extremes && f12::ChosenFanSetting(values).target_c == PRVSLY_FAN_TEMP_MIN + (step * PRVSLY_FAN_TEMP_STEP);
  }
  values.SetChoice(f12::Setting::FanTarget, kSteps + 3);
  Check(extremes && f12::ChosenFanSetting(values).target_c == PRVSLY_FAN_TEMP_MAX, kName,
        "each step of the target sets its temperature, one past the last the highest");

  f12::ShowFanSetting({.mode = FanMode::OnOff, .on_c = 60, .off_c = 55}, values);
  values.SetChoice(f12::Setting::FanOnTemp, 2);
  f12::FollowFanChange(f12::Setting::FanOnTemp, values);
  Check(f12::ChosenFanSetting(values).on_c == 50 && f12::ChosenFanSetting(values).off_c == 45, kName,
        "On moved down to Off's temperature or below takes Off along, a step below it");
  values.SetChoice(f12::Setting::FanOffTemp, 7);
  f12::FollowFanChange(f12::Setting::FanOffTemp, values);
  Check(f12::ChosenFanSetting(values).off_c == 70 && f12::ChosenFanSetting(values).on_c == 75, kName,
        "Off moved up to On's temperature or above takes On along, a step above it");
  values.SetChoice(f12::Setting::FanOffTemp, 1);
  f12::FollowFanChange(f12::Setting::FanOffTemp, values);
  Check(f12::ChosenFanSetting(values).off_c == 40 && f12::ChosenFanSetting(values).on_c == 75, kName,
        "Off below On leaves On where it is");
}

void TestConnection() {
  Check(f12::ConnectionChoice(PRVSLY_NETWORK_OFF) == 0 && f12::ConnectionChoice(PRVSLY_NETWORK_ETHERNET) == 1 &&
            f12::ConnectionChoice(PRVSLY_NETWORK_WIFI) == 2 && f12::ConnectionChoice("token-ring") == 0,
        kName, "each connection its radio button, anything unknown off, as the Pi takes it");
  Check(std::string_view{f12::ConnectionValue(1)} == PRVSLY_NETWORK_ETHERNET && std::string_view{f12::ConnectionValue(2)} == PRVSLY_NETWORK_WIFI &&
            std::string_view{f12::ConnectionValue(9)} == PRVSLY_NETWORK_OFF,
        kName, "and each button its connection, one outside off");
  Check(OptionsOf(f12::Setting::Connection).size() == 3, kName, "as many buttons as connections");
}

void TestTimeZone() {
  Check(f12::TimeZoneChoice(0) == 12 && f12::TimeZoneChoice(60) == 13 && f12::TimeZoneChoice(-720) == 0 && f12::TimeZoneChoice(840) == 26,
        kName, "UTC is the thirteenth step, UTC+1 the next, UTC-12 the first and UTC+14 the last");
  Check(f12::TimeZoneChoice(330) == 18 && f12::TimeZoneChoice(-210) == 8 && f12::TimeZoneChoice(29) == 12 &&
            f12::TimeZoneChoice(2000) == 26 && f12::TimeZoneChoice(-2000) == 0,
        kName, "a zone between whole hours shows the nearest, half an hour away from UTC, and one outside the nearer end");
  Check(f12::TimeZoneMinutes(0) == -720 && f12::TimeZoneMinutes(12) == 0 && f12::TimeZoneMinutes(13) == 60 &&
            f12::TimeZoneMinutes(26) == 840 && f12::TimeZoneMinutes(-3) == -720 && f12::TimeZoneMinutes(40) == 840,
        kName, "each step sets its minutes east of UTC, a step outside the nearer end's");
  const std::span<const std::string_view> zones = OptionsOf(f12::Setting::TimeZone);
  bool same = zones.size() == static_cast<std::size_t>(f12::TimeZoneChoice(f12::kTimeZoneHoursMax * static_cast<int>(prvsly::kMinutesPerHour)) + 1);
  for (std::size_t step = 0; step < zones.size(); ++step) {
    const int hours = f12::TimeZoneMinutes(static_cast<int>(step)) / static_cast<int>(prvsly::kMinutesPerHour);
    same = same && zones[step] == (hours == 0 ? std::string{"UTC"} : "UTC" + std::string{hours > 0 ? "+" : ""} + std::to_string(hours));
  }
  Check(same, kName, "and the stepper's words say the zones the steps set");
}

/**
 * @brief A network as a scan gives it.
 * @param name Its name, at most 32 bytes.
 * @param signal Its signal in dBm.
 * @param secure Whether it needs a password.
 * @return It.
 */
prvsly_wifi_network Network(std::string_view name, int signal, bool secure) {
  prvsly_wifi_network network{};
  network.ssid_length = static_cast<unsigned>(name.copy(network.ssid, sizeof network.ssid - 1));
  network.signal = signal;
  network.secure = secure ? 1 : 0;
  return network;
}

/// What the Network panel shows of a Pi on Ethernet with a Wi-Fi file.
const f12::NetworkSettings kNetwork{.connection = PRVSLY_NETWORK_ETHERNET,
                                    .time_zone = 60,
                                    .time_zone_nextstep = true,
                                    .wifi = {.name = "Home", .password = "secret password", .country = "AT"}};

/// What the Administration panel shows of a Pi with every switch off.
const f12::AdministrationSettings kAdministration{.web_ui = false, .admin_address = false, .utcp = false};

void TestNetworkShown() {
  f12::MenuValues values;
  f12::ShowNetworkSettings(kNetwork, values);
  Check(values.Choice(f12::Setting::Connection) == 1 && values.Choice(f12::Setting::TimeZone) == 13 &&
            values.On(f12::Setting::TimeZoneNextstep),
        kName, "the connection, the time zone and its switch for NeXTSTEP shown");
  Check(values.Text(f12::Setting::WifiName) == "Home" && values.Text(f12::Setting::WifiPassword) == "secret password" &&
            values.Text(f12::Setting::WifiCountry) == "AT",
        kName, "and the Wi-Fi file's name, password and country");
  const prvsly::WifiConfig chosen = f12::ChosenWifiConfig(values);
  Check(chosen.name == "Home" && chosen.password == "secret password" && chosen.country == "AT", kName,
        "which come back as the Wi-Fi file to write");
  f12::NetworkSettings none{};
  // One byte more than the Wi-Fi password's entry holds, which is far less
  // than an entry of the admin password holds (`f12::kTextMax`).
  const std::string long_password(prvsly::kWifiPasswordBytesMax + 1, '1');
  none.wifi.password = long_password;
  f12::ShowNetworkSettings(none, values);
  Check(values.Choice(f12::Setting::Connection) == 0 && values.Text(f12::Setting::WifiPassword).empty() &&
            values.Choice(f12::Setting::TimeZone) == 12 && !values.On(f12::Setting::TimeZoneNextstep) &&
            values.Text(f12::Setting::WifiName).empty() && values.Text(f12::Setting::WifiCountry) == prvsly::kWifiCountryDefault,
        kName, "the defaults show off, UTC not applied to NeXTSTEP and no network, and a password too long for its entry none");
  const std::string longest_password(prvsly::kWifiPasswordBytesMax, '1');
  none.wifi.password = longest_password;
  f12::ShowNetworkSettings(none, values);
  Check(values.Text(f12::Setting::WifiPassword) == longest_password, kName, "a password as long as its entry holds shows whole");
}

/** @brief The Administration panel's switches show the settings, and on by default. */
void TestAdministrationShown() {
  f12::MenuValues values;
  f12::ShowAdministrationSettings(kAdministration, values);
  Check(!values.On(f12::Setting::WebUi) && !values.On(f12::Setting::AdminAddress) && !values.On(f12::Setting::Utcp), kName,
        "the web UI, the admin's address at start and UTCP shown");
  f12::ShowAdministrationSettings({}, values);
  Check(values.On(f12::Setting::WebUi) && values.On(f12::Setting::AdminAddress) && values.On(f12::Setting::Utcp), kName,
        "the defaults show the web UI, its address at start and UTCP on");
}

void TestNetworks() {
  std::array<prvsly_wifi_network, 4> found{Network("Weak", -80, true), Network("Home", -40, true), Network("Guest", -60, false),
                                           Network("Other", -40, false)};
  f12::OrderNetworks(found);
  Check(std::string_view{found[0].ssid} == "Home" && std::string_view{found[1].ssid} == "Other" &&
            std::string_view{found[2].ssid} == "Guest" && std::string_view{found[3].ssid} == "Weak",
        kName, "the networks found are listed the strongest first, two as strong in the order heard");
  f12::MenuValues values;
  f12::ShowNetworkSettings(kNetwork, values);
  values.SetText(f12::Setting::WifiName, "Guest");
  f12::ShowNetworks(found, values);
  Check(values.Rows(f12::Setting::WifiNetwork) == 4 && values.Choice(f12::Setting::WifiNetwork) == 2, kName,
        "the list has a row for each, and stands on the network the name says");
  values.SetText(f12::Setting::WifiName, "Elsewhere");
  f12::ShowNetworks(found, values);
  Check(values.Choice(f12::Setting::WifiNetwork) == 0, kName, "or on the strongest, where the name says none of them");
  f12::ShowNetworks({}, values);
  Check(values.Rows(f12::Setting::WifiNetwork) == 0, kName, "and a scan that found none leaves the list empty");
  const std::string longest(prvsly::kSsidBytesMax, 'n');
  Check(f12::NetworkName(found[0]) == "Home" && f12::NetworkName(Network(longest, -50, false)) == longest, kName,
        "a network's name is its recorded bytes, 32 of them at most");
}

void TestChooseNetwork() {
  const std::array<prvsly_wifi_network, 3> found{Network("Home", -40, true), Network("Guest", -60, false), Network("Neighbour", -70, true)};
  f12::MenuValues values;
  f12::ShowNetworkSettings(kNetwork, values);
  f12::ShowNetworks(found, values);
  values.SetChoice(f12::Setting::WifiNetwork, 1);
  f12::FollowNetworkChange(f12::Setting::WifiNetwork, values, found, kNetwork.wifi);
  Check(values.Text(f12::Setting::WifiName) == "Guest" && values.Text(f12::Setting::WifiPassword).empty() &&
            values.Choice(f12::Setting::Connection) == f12::ConnectionChoice(PRVSLY_NETWORK_WIFI),
        kName, "an open network chosen is the name, with no password, and the connection Wi-Fi");
  values.SetChoice(f12::Setting::WifiNetwork, 0);
  f12::FollowNetworkChange(f12::Setting::WifiNetwork, values, found, kNetwork.wifi);
  Check(values.Text(f12::Setting::WifiName) == "Home" && values.Text(f12::Setting::WifiPassword) == "secret password", kName,
        "the network the file names keeps the file's password");
  values.SetChoice(f12::Setting::WifiNetwork, 2);
  f12::FollowNetworkChange(f12::Setting::WifiNetwork, values, found, kNetwork.wifi);
  Check(values.Text(f12::Setting::WifiName) == "Neighbour" && values.Text(f12::Setting::WifiPassword).empty(), kName,
        "another secure one waits for its own");
  values.SetText(f12::Setting::WifiName, "Typed");
  f12::FollowNetworkChange(f12::Setting::WifiName, values, found, kNetwork.wifi);
  values.SetChoice(f12::Setting::WifiNetwork, 7);
  f12::FollowNetworkChange(f12::Setting::WifiNetwork, values, found, kNetwork.wifi);
  Check(values.Text(f12::Setting::WifiName) == "Typed", kName, "another change, and a row past the networks, leave the name");
}

/** @brief Every valid credential byte survives selection, file writing and rereading. */
void TestNetworkByteIdentity() {
  constexpr char name_bytes[]{'C', 'a', 'f', static_cast<char>(0xC3), static_cast<char>(0xA9), ' ', '"', '\\', '\t', static_cast<char>(0xFF)};
  constexpr char password_bytes[]{'s', 'e', 'c', 'r', 'e', 't', ' ', '"', '\\', static_cast<char>(0xFF)};
  const std::string_view name{name_bytes, sizeof name_bytes};
  const std::string_view password{password_bytes, sizeof password_bytes};
  const std::array<prvsly_wifi_network, 1> found{Network(name, -50, true)};
  const prvsly::WifiConfig saved{.name = name, .password = password, .country = "AT"};
  f12::MenuValues values;
  f12::ShowNetworkSettings({.wifi = saved}, values);
  f12::ShowNetworks(found, values);
  f12::FollowNetworkChange(f12::Setting::WifiNetwork, values, found, saved);
  const prvsly::WifiConfig chosen = f12::ChosenWifiConfig(values);
  Check(chosen.name == name && chosen.password == password && prvsly::WifiConfigFault(chosen).empty(), kName,
        "the menu keeps every permitted name and password byte");
  std::array<char, prvsly::kWifiConfigBytesMax> text{};
  const std::size_t written = prvsly::FormatWifiConfig(chosen, text);
  const prvsly::WifiConfig back = prvsly::ParseWifiConfig({text.data(), written});
  Check(written != 0 && back.name == name && back.password == password && back.country == "AT", kName,
        "the selected credentials read back byte for byte");
}

/** @brief Names with embedded NUL bytes stay distinct and cannot be written. */
void TestNetworkEmbeddedNul() {
  constexpr char first_bytes[]{'T', 'w', 'i', 'n', '\0', 'A'};
  constexpr char second_bytes[]{'T', 'w', 'i', 'n', '\0', 'B'};
  const std::string_view first{first_bytes, sizeof first_bytes};
  const std::string_view second{second_bytes, sizeof second_bytes};
  const std::array<prvsly_wifi_network, 2> found{Network(first, -50, true), Network(second, -40, true)};
  f12::MenuValues values;
  f12::ShowNetworkSettings(kNetwork, values);
  values.SetText(f12::Setting::WifiName, second);
  f12::ShowNetworks(found, values);
  Check(values.Choice(f12::Setting::WifiNetwork) == 1 && f12::NetworkName(found[0]) == first && f12::NetworkName(found[1]) == second,
        kName, "the list compares and returns the full names past an embedded NUL");
  f12::FollowNetworkChange(f12::Setting::WifiNetwork, values, found, kNetwork.wifi);
  const prvsly::WifiConfig chosen = f12::ChosenWifiConfig(values);
  Check(chosen.name == second && !prvsly::WifiConfigFault(chosen).empty() && f12::ConnectionToWrite(values, found) == nullptr, kName,
        "selection preserves the invalid byte so validation rejects the write");
}

void TestNetworkNote() {
  Check(f12::NetworkNote(Network("Home", -40, true)) == "secure, strong" && f12::NetworkNote(Network("Guest", f12::kStrongSignal, false)) == "open, strong",
        kName, "a network heard at -60 dBm or more is strong, secure or open, in the mockup's words");
  Check(f12::NetworkNote(Network("Near", f12::kStrongSignal - 1, true)) == "secure, good" &&
            f12::NetworkNote(Network("Near", f12::kGoodSignal, false)) == "open, good",
        kName, "down to -70 dBm good");
  Check(f12::NetworkNote(Network("Far", f12::kGoodSignal - 1, true)) == "secure, weak" && f12::NetworkNote(Network("Far", -95, false)) == "open, weak",
        kName, "and below it weak");
}

void TestConnectionWritten() {
  const std::array<prvsly_wifi_network, 1> found{Network("Neighbour", -70, true)};
  f12::MenuValues values;
  f12::ShowNetworkSettings(kNetwork, values);
  values.SetChoice(f12::Setting::Connection, f12::ConnectionChoice(PRVSLY_NETWORK_WIFI));
  Check(f12::WifiFault(values, found).empty() && std::string_view{f12::ConnectionToWrite(values, found)} == PRVSLY_NETWORK_WIFI, kName,
        "Wi-Fi is written with a network the Pi can join");
  values.SetText(f12::Setting::WifiName, "");
  Check(!f12::WifiFault(values, found).empty() && f12::ConnectionToWrite(values, found) == nullptr, kName,
        "and not without one, so a Pi on Ethernet stays where it can be reached");
  values.SetText(f12::Setting::WifiName, "Neighbour");
  values.SetText(f12::Setting::WifiPassword, "");
  Check(!f12::WifiFault(values, found).empty() && f12::ConnectionToWrite(values, found) == nullptr, kName,
        "nor with a secure network the scan found and no password for it");
  values.SetText(f12::Setting::WifiPassword, "short");
  Check(!f12::WifiFault(values, found).empty() && f12::ConnectionToWrite(values, found) == nullptr, kName,
        "nor with a password WPA refuses");
  values.SetChoice(f12::Setting::Connection, f12::ConnectionChoice(PRVSLY_NETWORK_OFF));
  Check(std::string_view{f12::ConnectionToWrite(values, found)} == PRVSLY_NETWORK_OFF, kName, "and off or Ethernet whatever the Wi-Fi file says");
}

/**
 * @brief The web UI's switch and the HTTP admin's start counter: switched on,
 *        the counter is reset through the admin's one reset, which writes
 *        `starts=0` and lets a counter that kept the admin off start it
 *        again; left as it was, or switched off, it is not reset.
 */
void TestAdminStarts() {
  f12::MenuValues values;
  f12::ShowAdministrationSettings(kAdministration, values);
  values.SetOn(f12::Setting::WebUi, true);
  prvsly::admin::MemoryStartsFile file;
  file.written = "starts=2\n";
  Check(f12::AdminStartsToReset(false, values) && prvsly::admin::ResetAdminStarts(file) && file.written == "starts=0\n" && file.Boot(),
        kName, "the web UI switched on resets the admin's start counter to starts=0, so the admin starts at the next boot");
  Check(!f12::AdminStartsToReset(true, values), kName, "a web UI on as the menu opened and on as it closes leaves the counter");
  values.SetOn(f12::Setting::WebUi, false);
  Check(!f12::AdminStartsToReset(false, values) && !f12::AdminStartsToReset(true, values), kName,
        "and so does a web UI off as the menu closes");
}

/**
 * @brief An HTTP admin its start counter keeps off shows as the web UI
 *        switched off, which switching it on then sets free.
 */
void TestAdminHeldOff() {
  f12::AdministrationSettings held = kAdministration;
  held.web_ui = true;
  held.admin_held_off = true;
  f12::MenuValues values;
  f12::ShowAdministrationSettings(held, values);
  Check(!values.On(f12::Setting::WebUi), kName, "the web UI on, but the admin kept off by its counter, shows the switch off");
  values.SetOn(f12::Setting::WebUi, true);
  Check(f12::AdminStartsToReset(false, values), kName, "and switching it on sets the counter back");
  held.admin_held_off = false;
  f12::ShowAdministrationSettings(held, values);
  Check(values.On(f12::Setting::WebUi), kName, "without the counter in the way the switch shows the web UI as it is");
}

}  // namespace

/**
 * @brief Opens the menu on each machine's settings and closes it untouched: the settings it chooses must be the ones it
 *        opened with, or closing the menu would write the NeXT's settings back and reset the machine.
 */
void TestUntouchedMenuChoosesTheShownSettings() {
  for (std::size_t machine = 0; machine < prvsly::next::kMachines.size(); ++machine) {
    for (std::size_t memory = 0; memory < prvsly::next::kMemorySizes.size(); ++memory) {
      for (const bool none : {false, true}) {
        NextSettings shown = kSome;
        shown.machine = machine;
        shown.memory = none ? std::nullopt : std::optional<std::size_t>{memory};
        shown.dimension = shown.dimension && machine < kStation;
        f12::MenuValues values;
        f12::ShowNextSettings(shown, values);
        Check(f12::ChosenNextSettings(values, shown) == shown, kName,
              "an untouched menu chooses the settings it opened with");
      }
    }
  }
}

void TestClosing() {
  using prvsly::machine::AfterSettings;
  Check(f12::AfterSettingsOf(f12::Action::RestartNext) == AfterSettings::RestartNext &&
            f12::AfterSettingsOf(f12::Action::RestartPreviously) == AfterSettings::RestartPi &&
            f12::AfterSettingsOf(f12::Action::PowerOff) == AfterSettings::PowerOffPi,
        kName, "Restart NeXT restarts the NeXT, Restart Previously the Pi, and Power Off switches the Pi off");
  Check(f12::AfterSettingsOf(f12::Action::None) == AfterSettings::Nothing && f12::AfterSettingsOf(f12::Action::Hide) == AfterSettings::Nothing &&
            f12::AfterSettingsOf(f12::Action::Eject) == AfterSettings::Nothing,
        kName, "a menu closed without one of them, by Hide or after any other action, only closes");
}

int main() {
  TestConnection();
  TestTimeZone();
  TestNetworkShown();
  TestNetworks();
  TestChooseNetwork();
  TestNetworkByteIdentity();
  TestNetworkEmbeddedNul();
  TestNetworkNote();
  TestConnectionWritten();
  TestAdministrationShown();
  TestAdminStarts();
  TestAdminHeldOff();
  TestPictureSize();
  TestResolutionAndOutput();
  TestSoundPlaying();
  TestVolume();
  TestBootScreenSeconds();
  TestFan();
  TestShown();
  TestChosen();
  TestFileMachine();
  TestDimension();
  TestCustomMemory();
  TestCpuClock();
  TestNewMachine();
  TestDrives();
  TestInsert();
  TestUntouchedMenuChoosesTheShownSettings();
  TestClosing();
  return prvsly::test::Finish();
}
