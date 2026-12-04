/**
 * @file menu_settings.cpp
 * @brief The F12 menu's values and the NeXT's settings: see
 *        `menu_settings.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/menu_settings.hpp"

#include "core/memory/span_at.hpp"
#include "core/network/time_zone.hpp"
#include "core/next/next_choices.hpp"
#include "core/next/next_images.hpp"
#include "core/settings/config_text.hpp"
#include "interface/admin-machine/machine_catalogue.hpp"
#include "interface/admin-machine/machine_settings.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string_view>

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

/// The NeXTdimension memory slider's 32 MB step, its default where Previous's
/// banks have a layout the four choices do not name: `2`.
constexpr std::size_t kDimensionMemoryDefault = 2;

/**
 * @brief The NeXTdimension memory shown for settings.
 * @param settings The settings as read from Previous.
 * @return Their layout's place, or `kDimensionMemoryDefault` for another one.
 */
std::size_t ShownDimensionMemory(const machine::NextSettings &settings) {
  return settings.dimension_memory.value_or(kDimensionMemoryDefault);
}

/**
 * @brief Shows a machine as the Machine panel chooses it: the machine, its
 *        board on the shelf, and its model among those the board comes in.
 * @param machine The machine's place in `next::kMachines`, any; one out of
 *        range is the first.
 * @param values Where the values go.
 */
void ShowMachine(std::size_t machine, MenuValues &values) {
  const std::size_t known = machine < next::kMachines.size() ? machine : 0;
  const next::Machine &shown = At(std::span{next::kMachines}, known);
  values.SetChoice(Setting::Machine, static_cast<int>(known));
  values.SetChoice(Setting::Model, static_cast<int>(next::ModelPlaceOf(shown.model)));
  values.SetRows(Setting::Variant, static_cast<int>(next::VariantsOf(shown.model)));
  values.SetChoice(Setting::Variant, static_cast<int>(next::VariantOf(shown)));
}

/// Percent in a whole: `100`, `scale`'s `1.0`.
constexpr double kPercent = 100.0;
/// The picture size slider's last step: `4`, for 100 %.
constexpr int kLastPictureSize = static_cast<int>((PRVSLY_SCALE_MAX * kPercent) - kPictureSizeMin) / kPictureSizeStep;
/// The volume slider's last step: `10`, for 100 %.
constexpr int kLastVolume = PRVSLY_SETTING_VOLUME_MAX / kVolumeStep;
/// The resolutions, in the radio buttons' order.
constexpr std::array<const char *, 4> kResolutionValues{PRVSLY_RESOLUTION_AUTO, PRVSLY_RESOLUTION_1080,
                                                       PRVSLY_RESOLUTION_720, PRVSLY_RESOLUTION_768};
/// The outputs, in the radio buttons' order, the mockup's: automatic, a USB
/// sound device, HDMI and the headphone jack.
constexpr std::array<const char *, 4> kOutputValues{PRVSLY_AUDIO_OUT_AUTO, PRVSLY_AUDIO_OUT_USB, PRVSLY_AUDIO_OUT_HDMI,
                                                    PRVSLY_AUDIO_OUT_ANALOG};
/// The connections, in the radio buttons' order, off first, which is also
/// what an unknown value is.
constexpr std::array<const char *, 3> kConnectionValues{PRVSLY_NETWORK_OFF, PRVSLY_NETWORK_ETHERNET, PRVSLY_NETWORK_WIFI};
/// The last step of each of the Cooling panel's sliders: `8`, for
/// `PRVSLY_FAN_TEMP_MAX` and `PRVSLY_FAN_OFF_TEMP_MAX`.
constexpr int kLastFanTemp = (PRVSLY_FAN_TEMP_MAX - PRVSLY_FAN_TEMP_MIN) / PRVSLY_FAN_TEMP_STEP;
static_assert(PRVSLY_FAN_OFF_TEMP_MIN + PRVSLY_FAN_HYSTERESIS_C == PRVSLY_FAN_TEMP_MIN &&
                  PRVSLY_FAN_OFF_TEMP_MAX + PRVSLY_FAN_HYSTERESIS_C == PRVSLY_FAN_TEMP_MAX &&
                  PRVSLY_FAN_HYSTERESIS_C == PRVSLY_FAN_TEMP_STEP,
              "the Off slider's steps lie one step below the On slider's, as FollowFanChange() takes them");
/// The time zone's last step: `26`, for UTC+14.
constexpr int kLastTimeZone = kTimeZoneHoursMax - kTimeZoneHoursMin;
/// What the Network panel's list says beside a network, in the mockup's
/// words (`docs/f12-mockup/desk.html`): a row for the secure networks and
/// one for the open, each strong, good and weak.
constexpr std::array<std::array<std::string_view, 3>, 2> kNetworkNotes{{
    {"secure, strong", "secure, good", "secure, weak"},
    {"open, strong", "open, good", "open, weak"},
}};
/// The row of `kNetworkNotes` for a network with a password: `0`.
constexpr std::size_t kSecureNotes = 0;
/// The row for an open one: `1`.
constexpr std::size_t kOpenNotes = 1;
/// The column for a network heard at `kStrongSignal` or louder: `0`.
constexpr std::size_t kStrongNote = 0;
/// The column for one heard down to `kGoodSignal`: `1`.
constexpr std::size_t kGoodNote = 1;
/// The column for one heard more weakly: `2`.
constexpr std::size_t kWeakNote = 2;
/// The fault of a secure network the scan found, chosen without a password.
constexpr std::string_view kNeedsPassword = "the network needs its password";

/**
 * @brief Sets an entry of the Network panel to a text, or empties it where
 *        the text is longer than the entry holds (`Control::length_max`), so
 *        it never shows more than could be typed into it.
 * @param values The values.
 * @param setting The entry's value, one of the Network panel's entries.
 * @param text The text.
 */
void ShowText(MenuValues &values, Setting setting, std::string_view text) {
  const Control *entry = ControlOf(PanelId::Network, setting);
  const std::size_t room = entry != nullptr ? std::min(entry->length_max, kTextMax) : kTextMax;
  if (text.size() > room || !values.SetText(setting, text)) {
    static_cast<void>(values.SetText(setting, {}));
  }
}

/**
 * @brief The board of a machine type as `previous.cfg` holds it.
 * @param kind The machine type, as the admin reads it (`admin::Describe()`).
 * @return The NeXT Computer's for `admin::MachineType::kNextComputer`, the
 *         NeXTcube's for `admin::MachineType::kNextCube`, the NeXTstation's for
 *         `admin::MachineType::kNextStation`; none for `admin::MachineType::kUnknown`.
 */
std::optional<next::Model> ModelOfKind(admin::MachineType kind) {
  switch (kind) {
    case admin::MachineType::kNextComputer:
      return next::Model::Cube030;
    case admin::MachineType::kNextCube:
      return next::Model::Cube040;
    case admin::MachineType::kNextStation:
      return next::Model::Station;
    case admin::MachineType::kUnknown:
      return std::nullopt;
  }
  return std::nullopt;
}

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

/**
 * @brief The step of a Cooling panel slider nearest to a temperature.
 * @param celsius The temperature, any whole degrees Celsius.
 * @param lowest The slider's first step's temperature: `PRVSLY_FAN_TEMP_MIN`
 *        or `PRVSLY_FAN_OFF_TEMP_MIN`.
 * @return The step, `0` to `kLastFanTemp`; one between two steps stands on the
 *         nearer, and one outside on the nearer end.
 */
int FanTempChoice(int celsius, int lowest) {
  return std::clamp((celsius - lowest + (PRVSLY_FAN_TEMP_STEP / 2)) / PRVSLY_FAN_TEMP_STEP, 0, kLastFanTemp);
}

/**
 * @brief The temperature a step of a Cooling panel slider sets.
 * @param choice The step, any; outside `0` to `kLastFanTemp`, the nearer end.
 * @param lowest The slider's first step's temperature, as above.
 * @return @p lowest and a `PRVSLY_FAN_TEMP_STEP` for each step.
 */
int FanTempValue(int choice, int lowest) { return lowest + (std::clamp(choice, 0, kLastFanTemp) * PRVSLY_FAN_TEMP_STEP); }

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

int OutputChoice(const char *value) {
  // The button whose value names the same output, which every unknown value
  // shares with automatic, and `headphones` with `analog`.
  const enum prvsly_audio_out output = prvsly_audio_out(value);
  for (std::size_t button = 0; button < kOutputValues.size(); ++button) {
    if (prvsly_audio_out(At(std::span{kOutputValues}, button)) == output) {
      return static_cast<int>(button);
    }
  }
  return 0;
}

const char *OutputValue(int choice) { return ValueOf(kOutputValues, choice); }

TextLine SoundPlayingText(enum prvsly_sound_plays playing, std::string_view name) {
  TextLine text;
  switch (playing) {
    case PRVSLY_PLAYS_USB:
      text << name << kUsbPlays;
      break;
    case PRVSLY_PLAYS_HDMI:
    case PRVSLY_PLAYS_HEADPHONE_JACK:
      text << name;
      break;
    case PRVSLY_PLAYS_NOTHING:
      text << kNothingPlays;
      break;
  }
  return text;
}

int VolumeChoice(int percent) {
  const int volume = std::clamp(percent, 0, PRVSLY_SETTING_VOLUME_MAX);
  return (volume + (kVolumeStep / 2)) / kVolumeStep;
}

int VolumePercent(int choice) { return std::clamp(choice, 0, kLastVolume) * kVolumeStep; }


int BootScreenSecondsChoice(int seconds) { return prvsly_boot_screen_seconds(seconds) - PRVSLY_BOOT_SCREEN_SECONDS_MIN; }

int BootScreenSecondsValue(int choice) {
  return PRVSLY_BOOT_SCREEN_SECONDS_MIN + std::clamp(choice, 0, PRVSLY_BOOT_SCREEN_SECONDS_MAX - PRVSLY_BOOT_SCREEN_SECONDS_MIN);
}

void ShowFanSetting(const FanSetting &setting, MenuValues &values) {
  values.SetChoice(Setting::Fan, static_cast<int>(setting.mode));
  values.SetChoice(Setting::FanTarget, FanTempChoice(setting.target_c, PRVSLY_FAN_TEMP_MIN));
  values.SetChoice(Setting::FanOnTemp, FanTempChoice(setting.on_c, PRVSLY_FAN_TEMP_MIN));
  values.SetChoice(Setting::FanOffTemp, FanTempChoice(setting.off_c, PRVSLY_FAN_OFF_TEMP_MIN));
}

FanSetting ChosenFanSetting(const MenuValues &values) {
  return {.mode = values.Choice(Setting::Fan) == static_cast<int>(FanMode::Hold) ? FanMode::Hold : FanMode::OnOff,
          .target_c = FanTempValue(values.Choice(Setting::FanTarget), PRVSLY_FAN_TEMP_MIN),
          .on_c = FanTempValue(values.Choice(Setting::FanOnTemp), PRVSLY_FAN_TEMP_MIN),
          .off_c = FanTempValue(values.Choice(Setting::FanOffTemp), PRVSLY_FAN_OFF_TEMP_MIN)};
}

void FollowFanChange(Setting changed, MenuValues &values) {
  // Off's step `n` lies a step below On's step `n`, so Off is below On while
  // its step is On's or lower.
  const int on = values.Choice(Setting::FanOnTemp);
  const int off = values.Choice(Setting::FanOffTemp);
  if (off <= on) {
    return;
  }
  if (changed == Setting::FanOnTemp) {
    values.SetChoice(Setting::FanOffTemp, on);
  } else if (changed == Setting::FanOffTemp) {
    values.SetChoice(Setting::FanOnTemp, off);
  }
}

void ShowNextSettings(const machine::NextSettings &settings, MenuValues &values) {
  for (const ChoiceField &choice : kChoices) {
    values.SetChoice(choice.setting, static_cast<int>(settings.*choice.field));
  }
  ShowMachine(settings.machine, values);
  values.SetRows(Setting::Memory, static_cast<int>(SizesOf(settings.machine)));
  values.SetChoice(Setting::Memory, static_cast<int>(ShownMemory(settings)));
  values.SetOn(Setting::Dimension, settings.dimension && At(std::span{next::kMachines}, settings.machine).model != next::Model::Station);
  values.SetChoice(Setting::DimensionMemory, static_cast<int>(ShownDimensionMemory(settings)));
  // A clock that is none of the steps, as the admin's 33 MHz on a plain
  // machine, chooses none of them, so any step picked is one to write.
  if (settings.cpu_clock) {
    values.SetChoice(Setting::CpuClock, static_cast<int>(*settings.cpu_clock));
  } else {
    values.ClearChoice(Setting::CpuClock);
  }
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
  chosen.dimension = values.On(Setting::Dimension) && ChosenMachine(values).model != next::Model::Station;
  const auto dimension_memory = static_cast<std::size_t>(values.Choice(Setting::DimensionMemory));
  if (shown.dimension_memory || (chosen.dimension && (chosen.dimension != shown.dimension || chosen.machine != shown.machine)) ||
      dimension_memory != ShownDimensionMemory(shown)) {
    chosen.dimension_memory = dimension_memory;
  }
  // A step chosen is written; none chosen leaves the clock as it is, unless
  // another machine was chosen, which takes its own.
  const int cpu_clock = values.Choice(Setting::CpuClock);
  if (cpu_clock != kNoChoice) {
    chosen.cpu_clock = static_cast<std::size_t>(cpu_clock);
  } else if (chosen.machine != shown.machine) {
    chosen.cpu_clock = next::kOriginalCpuClock;
  }
  for (const SwitchField &on : kSwitches) {
    chosen.*on.field = values.On(on.setting);
  }
  for (const TestField &test : kTests) {
    chosen.tests.*test.field = values.On(test.setting);
  }
  return chosen;
}

machine::AfterSettings AfterSettingsOf(Action closing) {
  switch (closing) {
    case Action::RestartNext:
      return machine::AfterSettings::RestartNext;
    case Action::RestartPreviously:
      return machine::AfterSettings::RestartPi;
    case Action::PowerOff:
      return machine::AfterSettings::PowerOffPi;
    default:
      return machine::AfterSettings::Nothing;
  }
}

machine::NextSettings FileMachine(const machine::NextSettings &running, std::string_view file) {
  const ConfigRead read = ParseConfig(file);
  if (!read.settings || !HoldsSection(*read.settings, kSystemSection)) {
    return running;
  }
  const admin::MachineDescription described = admin::Describe(*read.settings);
  const std::optional<next::Model> model = ModelOfKind(described.kind);
  const std::optional<std::size_t> machine =
      model ? next::MachineOf(*model, described.turbo, described.colour) : std::nullopt;
  if (!machine) {
    return running;
  }
  next::Banks banks{};
  std::ranges::transform(described.banks, banks.begin(), [](std::int64_t megabytes) { return static_cast<int>(megabytes); });
  machine::NextSettings shown = running;
  shown.machine = *machine;
  shown.memory = next::MemorySizeOf(At(std::span{next::kMachines}, *machine), banks);
  return shown;
}

void FollowChange(Setting changed, MenuValues &values) {
  if (!ChoosesMachine(changed)) {
    return;
  }
  const auto place = std::min(static_cast<std::size_t>(values.Choice(Setting::Model)), next::kModels.size() - 1);
  const std::size_t machine =
      next::MachineFor(At(std::span{next::kModels}, place), static_cast<std::size_t>(values.Choice(Setting::Variant)));
  ShowMachine(machine, values);
  const std::size_t sizes = SizesOf(machine);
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
    const bool first_hard_disk = static_cast<std::size_t>(row) == next::kStartTarget && drive.device == next::ScsiDevice::HardDisk;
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

int ConnectionChoice(const char *value) {
  const std::string_view given{value};
  const auto found = std::ranges::find_if(kConnectionValues, [given](const char *each) { return given == each; });
  return found == kConnectionValues.end() ? 0 : static_cast<int>(found - kConnectionValues.begin());
}

const char *ConnectionValue(int choice) { return ValueOf(kConnectionValues, choice); }

int TimeZoneChoice(int minutes_east) {
  // Minutes in an int are fewer hours than an int holds, rounded or not.
  const auto hours = static_cast<int>(std::lround(static_cast<double>(minutes_east) / static_cast<double>(kMinutesPerHour)));
  return std::clamp(hours - kTimeZoneHoursMin, 0, kLastTimeZone);
}

int TimeZoneMinutes(int choice) {
  return (kTimeZoneHoursMin + std::clamp(choice, 0, kLastTimeZone)) * static_cast<int>(kMinutesPerHour);
}

void ShowNetworkSettings(const NetworkSettings &settings, MenuValues &values) {
  values.SetChoice(Setting::Connection, ConnectionChoice(settings.connection));
  values.SetChoice(Setting::TimeZone, TimeZoneChoice(settings.time_zone));
  values.SetOn(Setting::TimeZoneNextstep, settings.time_zone_nextstep);
  ShowText(values, Setting::WifiName, settings.wifi.name);
  ShowText(values, Setting::WifiPassword, settings.wifi.password);
  ShowText(values, Setting::WifiCountry, settings.wifi.country);
}

void ShowAdministrationSettings(const AdministrationSettings &settings, MenuValues &values) {
  values.SetOn(Setting::WebUi, settings.web_ui && !settings.admin_held_off);
  values.SetOn(Setting::AdminAddress, settings.admin_address);
  values.SetOn(Setting::Utcp, settings.utcp);
}

WifiConfig ChosenWifiConfig(const MenuValues &values) {
  return {.name = values.Text(Setting::WifiName),
          .password = values.Text(Setting::WifiPassword),
          .country = values.Text(Setting::WifiCountry)};
}

void OrderNetworks(std::span<prvsly_wifi_network> networks) {
  std::ranges::stable_sort(networks, std::ranges::greater{}, &prvsly_wifi_network::signal);
}

std::string_view NetworkName(const prvsly_wifi_network &network) {
  const std::span<const char> ssid{network.ssid};
  return {ssid.data(), std::min<std::size_t>(network.ssid_length, ssid.size() - 1)};
}

std::string_view NetworkNote(const prvsly_wifi_network &network) {
  std::size_t strength = kStrongNote;
  if (network.signal < kGoodSignal) {
    strength = kWeakNote;
  } else if (network.signal < kStrongSignal) {
    strength = kGoodNote;
  }
  return At(std::span{At(std::span{kNetworkNotes}, network.secure != 0 ? kSecureNotes : kOpenNotes)}, strength);
}

void ShowNetworks(std::span<const prvsly_wifi_network> networks, MenuValues &values) {
  const std::string_view name = values.Text(Setting::WifiName);
  const auto named = std::ranges::find_if(networks, [name](const prvsly_wifi_network &each) { return NetworkName(each) == name; });
  values.SetRows(Setting::WifiNetwork, static_cast<int>(networks.size()));
  values.SetChoice(Setting::WifiNetwork, named == networks.end() ? 0 : static_cast<int>(named - networks.begin()));
}

void FollowNetworkChange(Setting changed, MenuValues &values, std::span<const prvsly_wifi_network> networks,
                         const WifiConfig &saved) {
  const auto row = static_cast<std::size_t>(values.Choice(Setting::WifiNetwork));
  if (changed != Setting::WifiNetwork || row >= networks.size()) {
    return;
  }
  const prvsly_wifi_network &network = At(networks, row);
  const std::string_view name = NetworkName(network);
  ShowText(values, Setting::WifiName, name);
  ShowText(values, Setting::WifiPassword, network.secure != 0 && name == saved.name ? saved.password : std::string_view{});
  values.SetChoice(Setting::Connection, ConnectionChoice(PRVSLY_NETWORK_WIFI));
}

std::string_view WifiFault(const MenuValues &values, std::span<const prvsly_wifi_network> networks) {
  const WifiConfig config = ChosenWifiConfig(values);
  if (const std::string_view fault = WifiConfigFault(config); !fault.empty()) {
    return fault;
  }
  const bool secure_found = std::ranges::any_of(
      networks, [&config](const prvsly_wifi_network &each) { return each.secure != 0 && NetworkName(each) == config.name; });
  return secure_found && config.password.empty() ? kNeedsPassword : std::string_view{};
}

const char *ConnectionToWrite(const MenuValues &values, std::span<const prvsly_wifi_network> networks) {
  const char *value = ConnectionValue(values.Choice(Setting::Connection));
  if (std::string_view{value} == PRVSLY_NETWORK_WIFI && !WifiFault(values, networks).empty()) {
    return nullptr;
  }
  return value;
}

bool AdminStartsToReset(bool shown_on, const MenuValues &values) { return !shown_on && values.On(Setting::WebUi); }

}  // namespace prvsly::f12
