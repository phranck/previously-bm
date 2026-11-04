/**
 * @file menu_settings.cpp
 * @brief The F12 menu's values and the NeXT's settings: see
 *        `menu_settings.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/menu_settings.hpp"

#include "core/memory/span_at.hpp"
#include "core/next/next_choices.hpp"
#include "core/next/next_images.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>

namespace prvsly::f12 {

namespace {

/** @brief A choice of the settings and the value that shows it. */
struct ChoiceField {
  Setting setting = Setting::None;         ///< The value; none by default.
  std::size_t machine::NextSettings::*field = nullptr;  ///< The setting's member; none by default.
};

/// The choices, but the memory, which follows the machine.
constexpr std::array<ChoiceField, 3> kChoices{{
    {.setting = Setting::Machine, .field = &machine::NextSettings::machine},
    {.setting = Setting::MouseSpeed, .field = &machine::NextSettings::mouse_speed},
    {.setting = Setting::StartFrom, .field = &machine::NextSettings::start_from},
}};

/** @brief A switch of the settings and the value that shows it. */
struct SwitchField {
  Setting setting = Setting::None;     ///< The value; none by default.
  bool machine::NextSettings::*field = nullptr; ///< The setting's member; none by default.
};

/// The Machine panel's switches.
constexpr std::array<SwitchField, 3> kSwitches{{
    {.setting = Setting::SwapCommandAlternate, .field = &machine::NextSettings::swap_command_alternate},
    {.setting = Setting::EthernetConnected, .field = &machine::NextSettings::ethernet_connected},
    {.setting = Setting::VariableSpeed, .field = &machine::NextSettings::variable_speed},
}};

/** @brief A power-on test and the value that shows it. */
struct TestField {
  Setting setting = Setting::None;     ///< The value; none by default.
  bool machine::StartupTests::*field = nullptr; ///< The test's member; none by default.
};

/// The Startup panel's tests.
constexpr std::array<TestField, 8> kTests{{
    {.setting = Setting::MemoryTest, .field = &machine::StartupTests::memory_test},
    {.setting = Setting::ExtendedDiagnostics, .field = &machine::StartupTests::extended_diagnostics},
    {.setting = Setting::PowerOnTest, .field = &machine::StartupTests::power_on_test},
    {.setting = Setting::ShowDisplay, .field = &machine::StartupTests::show_display},
    {.setting = Setting::SoundOutTest, .field = &machine::StartupTests::sound_out_test},
    {.setting = Setting::LoopUntilKey, .field = &machine::StartupTests::loop_until_key},
    {.setting = Setting::ScsiTests, .field = &machine::StartupTests::scsi_tests},
    {.setting = Setting::Verbose, .field = &machine::StartupTests::verbose},
}};

/**
 * @brief The memory sizes a machine takes.
 * @param machine The machine's place in `next::kMachines`, any; one out of
 *        range is the first.
 * @return How many, the first of `next::kMemorySizes`.
 */
std::size_t SizesOf(std::size_t machine) {
  const std::size_t known = machine < next::kMachines.size() ? machine : 0;
  return next::MemoryOf(At(std::span{next::kMachines}, known)).size();
}

/**
 * @brief The memory the menu shows for settings.
 * @param settings The settings.
 * @return Their size's place, or the machine's largest for banks laid out
 *         otherwise.
 */
std::size_t ShownMemory(const machine::NextSettings &settings) { return settings.memory.value_or(SizesOf(settings.machine) - 1); }

/// Percent in a whole: `100`, `scale`'s `1.0`.
constexpr double kPercent = 100.0;
/// The picture size slider's last step: `4`, for 100 %.
constexpr int kLastPictureSize = static_cast<int>((PRVSLY_SCALE_MAX * kPercent) - kPictureSizeMin) / kPictureSizeStep;
/// The volume slider's last step: `10`, for 100 %.
constexpr int kLastVolume = PRVSLY_SETTING_VOLUME_MAX / kVolumeStep;
/// The resolutions, in the radio buttons' order.
constexpr std::array<const char *, 3> kResolutionValues{PRVSLY_RESOLUTION_AUTO, PRVSLY_RESOLUTION_1080,
                                                       PRVSLY_RESOLUTION_720};
/// The outputs, in the radio buttons' order, which is `prvsly_audio_out`'s.
constexpr std::array<const char *, 3> kOutputValues{PRVSLY_AUDIO_OUT_AUTO, PRVSLY_AUDIO_OUT_HDMI, PRVSLY_AUDIO_OUT_ANALOG};

/**
 * @brief The drive the Disks panel's list chooses.
 * @param values The values.
 * @param drives The drives.
 * @return The drive in the list's row; the last for a row past them.
 */
template <typename Drive>
Drive &ChosenDrive(const MenuValues &values, std::span<Drive, next::kDrives> drives) {
  const auto row = static_cast<std::size_t>(values.Choice(Setting::Drive));
  return At(drives, std::min(row, drives.size() - 1));
}

/**
 * @brief Fills the Disks panel's group from a drive.
 * @param drive The drive the list chooses.
 * @param values Where the values go: its kind's radio button, its
 *        connection, its write protection and whether it has a disk in it.
 */
void ShowDrive(const machine::DriveSettings &drive, MenuValues &values) {
  values.SetChoice(Setting::DriveKind, static_cast<int>(next::ScsiKindOf(drive.device)));
  values.SetOn(Setting::DriveConnected, drive.connected);
  values.SetOn(Setting::WriteProtected, drive.write_protected);
  values.SetDiskInDrive(drive.inserted);
}

/**
 * @brief A radio button's place among a table's values.
 * @param values The values, in the buttons' order.
 * @param choice The button, any.
 * @return Its value; the first, the default, for a button out of range.
 */
const char *ValueOf(std::span<const char *const> values, int choice) {
  return choice >= 0 && static_cast<std::size_t>(choice) < values.size() ? At(values, static_cast<std::size_t>(choice))
                                                                          : values.front();
}

}  // namespace

int PictureSizeChoice(double scale) {
  const double percent = prvsly_scale(scale) * kPercent;
  return std::clamp(static_cast<int>(std::lround((percent - kPictureSizeMin) / kPictureSizeStep)), 0, kLastPictureSize);
}

double PictureSizeScale(int choice) {
  return static_cast<double>(kPictureSizeMin + (std::clamp(choice, 0, kLastPictureSize) * kPictureSizeStep)) / kPercent;
}

int ResolutionChoice(const char *value) {
  // The button whose value asks for the same lines, which every unknown
  // value shares with automatic.
  const unsigned lines = prvsly_resolution_lines(value);
  for (std::size_t button = 0; button < kResolutionValues.size(); ++button) {
    if (prvsly_resolution_lines(At(std::span{kResolutionValues}, button)) == lines) {
      return static_cast<int>(button);
    }
  }
  return 0;
}

const char *ResolutionValue(int choice) { return ValueOf(kResolutionValues, choice); }

int OutputChoice(const char *value) { return static_cast<int>(prvsly_audio_out(value)); }

const char *OutputValue(int choice) { return ValueOf(kOutputValues, choice); }

int VolumeChoice(int percent) {
  const int volume = std::clamp(percent, 0, PRVSLY_SETTING_VOLUME_MAX);
  return (volume + (kVolumeStep / 2)) / kVolumeStep;
}

int VolumePercent(int choice) { return std::clamp(choice, 0, kLastVolume) * kVolumeStep; }

void ShowBootSettings(const boot::BootSettings &settings, MenuValues &values) {
  values.SetChoice(Setting::BootScreen, static_cast<int>(settings.kind));
  // The slider's steps run from the shortest time up, half a second apart.
  const double time = prvsly_boot_screen_time(settings.time);
  values.SetChoice(Setting::BootScreenTime,
                   static_cast<int>(std::lround((time - PRVSLY_BOOT_SCREEN_TIME_MIN) / PRVSLY_BOOT_SCREEN_TIME_STEP)));
}

boot::BootSettings ChosenBootSettings(const MenuValues &values) {
  const int kind = std::clamp(values.Choice(Setting::BootScreen), static_cast<int>(PRVSLY_BOOT_NONE),
                              static_cast<int>(PRVSLY_BOOT_ANIMATED));
  return {.kind = static_cast<enum prvsly_boot_screen>(kind),
          .time =
              prvsly_boot_screen_time(PRVSLY_BOOT_SCREEN_TIME_MIN +
                                      (static_cast<double>(values.Choice(Setting::BootScreenTime)) * PRVSLY_BOOT_SCREEN_TIME_STEP))};
}

void ShowNextSettings(const machine::NextSettings &settings, MenuValues &values) {
  for (const ChoiceField &choice : kChoices) {
    values.SetChoice(choice.setting, static_cast<int>(settings.*choice.field));
  }
  values.SetRows(Setting::Memory, static_cast<int>(SizesOf(settings.machine)));
  values.SetChoice(Setting::Memory, static_cast<int>(ShownMemory(settings)));
  for (const SwitchField &on : kSwitches) {
    values.SetOn(on.setting, settings.*on.field);
  }
  for (const TestField &test : kTests) {
    values.SetOn(test.setting, settings.tests.*test.field);
  }
  ShowDrive(ChosenDrive(values, std::span{settings.drives}), values);
}

machine::NextSettings ChosenNextSettings(const MenuValues &values, const machine::NextSettings &shown) {
  machine::NextSettings chosen = shown;
  for (const ChoiceField &choice : kChoices) {
    chosen.*choice.field = static_cast<std::size_t>(values.Choice(choice.setting));
  }
  const auto memory = static_cast<std::size_t>(values.Choice(Setting::Memory));
  if (shown.memory || chosen.machine != shown.machine || memory != ShownMemory(shown)) {
    chosen.memory = memory;
  }
  for (const SwitchField &on : kSwitches) {
    chosen.*on.field = values.On(on.setting);
  }
  for (const TestField &test : kTests) {
    chosen.tests.*test.field = values.On(test.setting);
  }
  return chosen;
}

void FollowChange(Setting changed, MenuValues &values) {
  if (changed != Setting::Machine) {
    return;
  }
  const std::size_t sizes = SizesOf(static_cast<std::size_t>(values.Choice(Setting::Machine)));
  values.SetRows(Setting::Memory, static_cast<int>(sizes));
  values.SetChoice(Setting::Memory, static_cast<int>(sizes - 1));
}

void FollowDriveChange(Setting changed, MenuValues &values, machine::Drives &drives) {
  machine::DriveSettings &drive = ChosenDrive(values, std::span{drives});
  switch (changed) {
    case Setting::Drive:
      ShowDrive(drive, values);
      break;
    case Setting::DriveKind: {
      const auto kind = static_cast<std::size_t>(values.Choice(changed));
      drive.device = At(std::span{next::kScsiKinds}, std::min(kind, next::kScsiKinds.size() - 1)).device;
      break;
    }
    case Setting::DriveConnected:
      drive.connected = values.On(changed);
      break;
    case Setting::WriteProtected:
      drive.write_protected = values.On(changed);
      break;
    default:
      break;
  }
}

void EjectDisk(MenuValues &values, machine::Drives &drives) {
  machine::DriveSettings &drive = ChosenDrive(values, std::span{drives});
  drive.inserted = false;
  drive.image.Clear();
  ShowDrive(drive, values);
}

bool InsertDisk(MenuValues &values, machine::Drives &drives, std::string_view image) {
  next::ImagePath path;
  const std::optional<next::ImageKind> kind = next::ImageKindOf(path.Set(image) ? path.FileName() : std::string_view{});
  if (!kind) {
    return false;
  }
  const int row = values.Choice(Setting::Drive);
  machine::DriveSettings &drive = ChosenDrive(values, std::span{drives});
  drive.inserted = true;
  drive.image = path;
  if (IsScsiDrive(row)) {
    if (drive.device == next::ScsiDevice::None) {
      drive.device = next::ScsiDeviceFor(*kind);
    }
    const bool first_hard_disk = row == 0 && drive.device == next::ScsiDevice::HardDisk;
    const auto rom_monitor = static_cast<int>(next::StartDeviceOf(next::BootDevice::RomMonitor));
    if (first_hard_disk && values.Choice(Setting::StartFrom) == rom_monitor) {
      values.SetChoice(Setting::StartFrom, static_cast<int>(next::StartDeviceOf(next::BootDevice::ScsiDisk)));
    }
  } else {
    drive.connected = true;
  }
  ShowDrive(drive, values);
  return true;
}

}  // namespace prvsly::f12
