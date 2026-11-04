//
// menu_settings_test.cpp
//
// Tests the F12 menu's values filled from the NeXT's settings and the
// settings they choose (interface/f12/menu_settings.hpp): every choice and
// switch shown and taken back, the memory a machine takes, banks laid out
// otherwise kept, a new machine's memory standing on its largest, the drive
// chosen shown and its changes and Eject taken into it, and the boot
// screen's kind and time shown and taken back.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/f12/menu_settings.hpp"

#include "core/testing/check.hpp"

#include <cmath>
#include <cstddef>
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
constexpr std::size_t kStationColor = 5;   ///< As `kCube`.

/// Settings with every value off its default.
constexpr NextSettings kSome{.machine = kCube,
                             .memory = 2,
                             .mouse_speed = 4,
                             .swap_command_alternate = true,
                             .ethernet_connected = true,
                             .variable_speed = true,
                             .start_from = 1,
                             .tests = {.memory_test = true, .loop_until_key = true, .verbose = true}};

void TestShown() {
  f12::MenuValues values;
  f12::ShowNextSettings(kSome, values);
  Check(values.Choice(f12::Setting::Machine) == static_cast<int>(kCube) && values.Choice(f12::Setting::Memory) == 2 &&
            values.Rows(f12::Setting::Memory) == 4 && values.Choice(f12::Setting::MouseSpeed) == 4 &&
            values.Choice(f12::Setting::StartFrom) == 1,
        kName, "the machine, its memory of the four sizes a cube takes, the mouse and the start device");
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

void TestNewMachine() {
  f12::MenuValues values;
  f12::ShowNextSettings(kSome, values);
  values.SetChoice(f12::Setting::Machine, static_cast<int>(kStationColor));
  f12::FollowChange(f12::Setting::Machine, values);
  Check(values.Rows(f12::Setting::Memory) == 3 && values.Choice(f12::Setting::Memory) == 2, kName,
        "a Color offers three sizes and stands on its largest");
  values.SetChoice(f12::Setting::Machine, static_cast<int>(kCubeTurbo));
  f12::FollowChange(f12::Setting::Machine, values);
  Check(values.Rows(f12::Setting::Memory) == 5 && values.Choice(f12::Setting::Memory) == 4 &&
            f12::ChosenNextSettings(values, kSome).memory == 4,
        kName, "a Turbo five, and the new machine's memory is chosen");
  f12::FollowChange(f12::Setting::Verbose, values);
  Check(values.Choice(f12::Setting::Memory) == 4, kName, "another change leaves the memory");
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

void TestBootScreen() {
  f12::MenuValues values;
  f12::ShowBootSettings({.kind = PRVSLY_BOOT_STILL, .time = 4.5}, values);
  Check(values.Choice(f12::Setting::BootScreen) == 1 && values.Choice(f12::Setting::BootScreenTime) == 5, kName,
        "the boot screen still for 4.5 s is the second radio button and the slider's sixth step");
  const prvsly::boot::BootSettings chosen = f12::ChosenBootSettings(values);
  Check(chosen.kind == PRVSLY_BOOT_STILL && chosen.time == 4.5, kName, "and is taken back as it was shown");
  f12::ShowBootSettings({}, values);
  Check(values.Choice(f12::Setting::BootScreen) == 2 && values.Choice(f12::Setting::BootScreenTime) == 3 &&
            f12::ChosenBootSettings(values) == prvsly::boot::BootSettings{},
        kName, "the defaults, animated for 3.5 s, come back unchanged");
  values.SetChoice(f12::Setting::BootScreen, 0);
  values.SetChoice(f12::Setting::BootScreenTime, 8);
  const prvsly::boot::BootSettings off = f12::ChosenBootSettings(values);
  Check(off.kind == PRVSLY_BOOT_NONE && off.time == 6.0, kName, "the first button is off, the last step 6 s");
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
            f12::ResolutionChoice("1280x720") == 2 && f12::ResolutionChoice("3840x2160") == 0,
        kName, "each resolution its button, anything unknown automatic");
  Check(std::string_view{f12::ResolutionValue(1)} == PRVSLY_RESOLUTION_1080 &&
            std::string_view{f12::ResolutionValue(2)} == PRVSLY_RESOLUTION_720 &&
            std::string_view{f12::ResolutionValue(7)} == PRVSLY_RESOLUTION_AUTO,
        kName, "and each button its resolution, one outside automatic");
  Check(f12::OutputChoice("hdmi") == 1 && f12::OutputChoice("analog") == 2 && f12::OutputChoice("headphones") == 2 &&
            f12::OutputChoice("") == 0,
        kName, "each output its button, both names of the headphone jack the third");
  Check(f12::OutputChoice("usb") >= static_cast<int>(OptionsOf(f12::Setting::Output).size()), kName,
        "usb chooses none of the buttons");
  Check(std::string_view{f12::OutputValue(2)} == PRVSLY_AUDIO_OUT_ANALOG && std::string_view{f12::OutputValue(-1)} == PRVSLY_AUDIO_OUT_AUTO,
        kName, "and the third button writes analog, one outside automatic");
  Check(OptionsOf(f12::Setting::Resolution).size() == 3 && OptionsOf(f12::Setting::Output).size() == 3, kName,
        "as many buttons as values");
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
        f12::MenuValues values;
        f12::ShowNextSettings(shown, values);
        Check(f12::ChosenNextSettings(values, shown) == shown, kName,
              "an untouched menu chooses the settings it opened with");
      }
    }
  }
}

int main() {
  TestPictureSize();
  TestResolutionAndOutput();
  TestVolume();
  TestShown();
  TestChosen();
  TestCustomMemory();
  TestNewMachine();
  TestDrives();
  TestInsert();
  TestBootScreen();
  TestUntouchedMenuChoosesTheShownSettings();
  return prvsly::test::Finish();
}
