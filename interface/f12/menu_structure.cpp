/**
 * @file menu_structure.cpp
 * @brief The Cockpit's structure: see `menu_structure.hpp`.
 *
 * Every label and choice is the mockup's (`docs/f12-mockup/desk.html`), whose
 * notes the layout holds (`menu_layout.hpp`), and every effect Previous's own
 * (`change.c`, P068's findings). `menu_layout_test.cpp` holds each label,
 * legend and choice the measured layout has to the layout's words.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/f12/menu_structure.hpp"

#include "core/cooling/fan_policy.hpp"
#include "core/input/keyboard_layout_table.hpp"
#include "core/memory/span_at.hpp"
#include "core/network/named_zone.hpp"
#include "core/network/time_zone_table.hpp"
#include "core/network/wifi_config.hpp"
#include "core/network/wifi_scan.hpp"
#include "core/next/next_choices.hpp"
#include "core/settings/settings.h"

#include <array>
#include <cstddef>
#include <span>
#include <string_view>

namespace prvsly::f12 {

namespace {

/**
 * @brief The words of a table of choices, as a control's options or ticks.
 *
 * Only the compiler runs it, as each table it fills is a constant, so the
 * kernel holds the words and not the code that picks them.
 *
 * @param items The choices (`core/next/next_choices.hpp`).
 * @param words The member holding each one's words.
 * @return Their words, in the table's order.
 */
template <typename Item, std::size_t Count>
consteval std::array<std::string_view, Count> Words(const std::array<Item, Count> &items, std::string_view Item::*words) {
  std::array<std::string_view, Count> found{};
  for (std::size_t at = 0; at < Count; ++at) {
    At(std::span{found}, at) = At(std::span{items}, at).*words;
  }
  return found;
}

// --- Info -------------------------------------------------------------------

/// The Info panel's readings of the NeXT and the product: machine, ROM,
/// speed and the product's release.
constexpr std::array kInfoNow{
    Control{.kind = Kind::Reading, .label = "Machine", .setting = Setting::Machine},
    Control{.kind = Kind::Reading, .label = "ROM", .setting = Setting::Rom},
    Control{.kind = Kind::Reading, .label = "Speed", .setting = Setting::Speed},
    Control{.kind = Kind::Reading, .label = "Previously", .setting = Setting::Version},
};
/// Its readings of what the NeXT runs on and of the Cockpit: display,
/// network, board and the Cockpit's own release.
constexpr std::array kInfoAround{
    Control{.kind = Kind::Reading, .label = "Display", .setting = Setting::Display},
    Control{.kind = Kind::Reading, .label = "Network", .setting = Setting::Address},
    Control{.kind = Kind::Reading, .label = "Board", .setting = Setting::Board},
    Control{.kind = Kind::Reading, .label = "Cockpit", .setting = Setting::CockpitVersion},
};
/// The caption under the drawing of the board: the product's name.
constexpr std::array kInfoPortrait{
    Control{.kind = Kind::Reading, .setting = Setting::Product},
};
/// The live Pi readings: the board at the left, its activity at the right.
constexpr std::array kInfoLive{
    Control{.kind = Kind::Reading, .label = "ARM", .setting = Setting::ArmClock},
    Control{.kind = Kind::Reading, .label = "Temperature", .setting = Setting::Temperature},
    Control{.kind = Kind::Reading, .label = "Power", .setting = Setting::Power},
    Control{.kind = Kind::Reading, .label = "Memory", .setting = Setting::MemoryAvailable},
    Control{.kind = Kind::Reading, .label = "Card", .setting = Setting::CardSpace},
    Control{.kind = Kind::Reading, .label = "Uptime", .setting = Setting::Uptime},
    Control{.kind = Kind::Reading, .label = "Load", .setting = Setting::LoadAverage},
    Control{.kind = Kind::Reading, .label = "Core 0", .setting = Setting::Core0},
    Control{.kind = Kind::Reading, .label = "Core 1", .setting = Setting::Core1},
    Control{.kind = Kind::Reading, .label = "Core 2", .setting = Setting::Core2},
    Control{.kind = Kind::Reading, .label = "Core 3", .setting = Setting::Core3},
    Control{.kind = Kind::Reading, .label = "Emulator", .setting = Setting::EmulatorActivity},
};
/// The Info panel's groups: the portrait, both columns of readings, then live.
constexpr std::array kInfoGroups{
    Group{.controls = kInfoPortrait},
    Group{.controls = kInfoNow},
    Group{.controls = kInfoAround},
    Group{.legend = "Live", .controls = kInfoLive},
};

// --- Disks ------------------------------------------------------------------

/// The drives the Disks panel lists: the SCSI targets, the optical drives, the floppy drive.
constexpr std::array<std::string_view, next::kDrives> kDrives{
    "SCSI Disk 0", "SCSI Disk 1",     "SCSI Disk 2",     "SCSI Disk 3",  "SCSI Disk 4",
    "SCSI Disk 5", "SCSI Disk 6",     "Optical Drive 0", "Optical Drive 1", "Floppy Drive"};
/// A SCSI target's kinds, as Previous names them: hard disk, CD-ROM, floppy or none.
constexpr std::array kDriveKinds = Words(next::kScsiKinds, &next::ScsiKind::name);

/// The list of drives, which chooses the one the group beside it shows.
constexpr std::array kDriveList{
    Control{.kind = Kind::List, .setting = Setting::Drive, .options = kDrives},
};
/// What the group shows of the chosen drive.
constexpr std::array kDriveControls{
    Control{.kind = Kind::Reading, .label = "Disk", .setting = Setting::DriveDisk},
    Control{.kind = Kind::Radio,
            .setting = Setting::DriveKind,
            .effect = Effect::RestartsNext,
            .options = kDriveKinds,
            .shown = Shown::ScsiDrive},
    Control{.kind = Kind::Switch,
            .label = "Drive Connected",
            .setting = Setting::DriveConnected,
            .effect = Effect::RestartsNext,
            .shown = Shown::OtherDrive},
    Control{.kind = Kind::Switch,
            .label = "Write Protected",
            .setting = Setting::WriteProtected,
            .effect = Effect::RestartsNextForHardDisk,
            .enabled = Enabled::NotStartDisk},
};
/// The Disks panel's groups: the list, and the group named after the chosen drive.
constexpr std::array kDisksGroups{
    Group{.controls = kDriveList},
    Group{.named_by = Setting::Drive, .controls = kDriveControls},
};
/// The Disks panel's buttons, left to right.
constexpr std::array kDisksButtons{
    Control{.kind = Kind::Button,
            .label = "Eject",
            .effect = Effect::Action,
            .action = Action::Eject,
            .enabled = Enabled::DiskInDrive},
    Control{.kind = Kind::Button,
            .label = "New Blank Disk...",
            .effect = Effect::Action,
            .action = Action::NewBlankDisk,
            .enabled = Enabled::BlankDiskDrive},
    Control{.kind = Kind::Button, .label = "Insert Disk...", .effect = Effect::Action, .action = Action::InsertDisk},
};

// --- Machine ----------------------------------------------------------------

/**
 * @brief The boards' names, as the shelf's things say them.
 *
 * Only the compiler runs it, as `Words()` above.
 *
 * @return `next::ModelNameOf()` of each of `next::kModels`, in its order.
 */
consteval std::array<std::string_view, next::kModels.size()> ModelNames() {
  std::array<std::string_view, next::kModels.size()> names{};
  for (std::size_t at = 0; at < names.size(); ++at) {
    At(std::span{names}, at) = next::ModelNameOf(At(std::span{next::kModels}, at));
  }
  return names;
}

/// The boards, as the shelf's things name them.
constexpr std::array kModelNames = ModelNames();
/// The models each board comes in, as the radio buttons name them.
constexpr std::array kVariantNames = Words(next::kVariants, &next::Variant::name);
/// The memory sizes, as the slider's figure says them.
constexpr std::array kMemory = Words(next::kMemorySizes, &next::MemorySize::name);
/// Their tick marks.
constexpr std::array kMemoryTicks = Words(next::kMemorySizes, &next::MemorySize::tick);
/// The NeXTdimension's memory sizes and their tick marks, 4 to 64 MB.
constexpr std::array<std::string_view, 4> kDimensionMemory{"4 MB", "16 MB", "32 MB", "64 MB"};
/// The NeXTdimension memory slider's tick marks, in megabytes.
constexpr std::array<std::string_view, 4> kDimensionMemoryTicks{"4", "16", "32", "64"};

/// The boards as a shelf of things, and beside it the models the chosen one
/// comes in as radio buttons, those it doesn't come in disabled
/// (`MenuValues::Rows()`); together they choose the machine.
constexpr std::array kMachineChoice{
    Control{.kind = Kind::Shelf, .setting = Setting::Model, .effect = Effect::RestartsNext, .options = kModelNames},
    Control{.kind = Kind::Radio, .setting = Setting::Variant, .effect = Effect::RestartsNext, .options = kVariantNames},
    Control{.kind = Kind::Switch,
            .label = "NeXTdimension",
            .setting = Setting::Dimension,
            .effect = Effect::RestartsNext,
            .shown = Shown::Cube},
};
/// The NeXTdimension's fixed processor, its ROM and its memory, while it holds one.
constexpr std::array kDimension{
    Control{.kind = Kind::Reading, .label = "Processor", .setting = Setting::DimensionProcessor, .shown = Shown::Dimension},
    Control{.kind = Kind::Button,
            .label = "Choose ROM...",
            .setting = Setting::DimensionRom,
            .effect = Effect::Action,
            .action = Action::ChooseDimensionRom,
            .shown = Shown::Dimension},
    Control{.kind = Kind::Reading, .setting = Setting::DimensionRom, .shown = Shown::Dimension},
    Control{.kind = Kind::Slider,
            .setting = Setting::DimensionMemory,
            .effect = Effect::RestartsNext,
            .options = kDimensionMemory,
            .ticks = kDimensionMemoryTicks,
            .unit = "MB",
            .shown = Shown::Dimension},
};
/// The button that chooses the ROM, the ROM file beside it, and the memory.
constexpr std::array kRomAndMemory{
    Control{.kind = Kind::Button,
            .label = "Choose ROM...",
            .setting = Setting::Rom,
            .effect = Effect::Action,
            .action = Action::ChooseRom},
    Control{.kind = Kind::Reading, .setting = Setting::Rom},
    Control{.kind = Kind::Slider,
            .setting = Setting::Memory,
            .effect = Effect::RestartsNext,
            .options = kMemory,
            .ticks = kMemoryTicks,
            .unit = "MB"},
};
/// The CPU clocks, as the slider's figure says them.
constexpr std::array kCpuClocks = Words(next::kCpuClocks, &next::CpuClock::name);
/// Their tick marks.
constexpr std::array kCpuClockTicks = Words(next::kCpuClocks, &next::CpuClock::tick);
/// How the NeXT runs: its Ethernet, Previous's variable speed, the CPU clock
/// while the speed is fixed, its steps past those the Pi keeps up with
/// disabled (`MenuValues::Rows()`), and on a board that boosts the ARM's
/// 1800 MHz, which the firmware takes as the Pi starts.
constexpr std::array kRunning{
    Control{.kind = Kind::Switch,
            .label = "Ethernet Connected",
            .setting = Setting::EthernetConnected,
            .effect = Effect::AtOnce},
    Control{.kind = Kind::Switch, .label = "Variable Speed", .setting = Setting::VariableSpeed, .effect = Effect::RestartsNext},
    Control{.kind = Kind::Slider,
            .setting = Setting::CpuClock,
            .effect = Effect::RestartsNext,
            .options = kCpuClocks,
            .ticks = kCpuClockTicks,
            .unit = "CPU Clock",
            .enabled = Enabled::FixedSpeed},
    Control{.kind = Kind::Switch,
            .label = "ARM at 1800 MHz",
            .setting = Setting::ArmBoost,
            .effect = Effect::AfterRestart,
            .shown = Shown::ArmBoost},
};
/// The Machine panel's groups.
constexpr std::array kMachineGroups{
    Group{.legend = "Machine", .controls = kMachineChoice},
    Group{.legend = "NeXTdimension", .controls = kDimension},
    Group{.legend = "ROM and Memory", .controls = kRomAndMemory},
    Group{.legend = "Running", .controls = kRunning},
};

// --- Startup ----------------------------------------------------------------

/// What the NeXT starts from, as Previous's Boot dialog offers it.
constexpr std::array kStartDevices = Words(next::kStartDevices, &next::StartDevice::name);

/// The start device as radio buttons.
constexpr std::array kStartFrom{
    Control{.kind = Kind::Radio, .setting = Setting::StartFrom, .effect = Effect::RestartsNext, .options = kStartDevices},
};
/// The power-on tests, in the mockup's order, row by row.
constexpr std::array kTests{
    Control{.kind = Kind::Switch, .label = "Memory Test", .setting = Setting::MemoryTest, .effect = Effect::RestartsNext},
    Control{.kind = Kind::Switch,
            .label = "Extended Diagnostics",
            .setting = Setting::ExtendedDiagnostics,
            .effect = Effect::RestartsNext},
    Control{.kind = Kind::Switch, .label = "Power-On Test", .setting = Setting::PowerOnTest, .effect = Effect::RestartsNext},
    Control{.kind = Kind::Switch, .label = "Show the Display", .setting = Setting::ShowDisplay, .effect = Effect::RestartsNext},
    Control{.kind = Kind::Switch, .label = "Sound Out Test", .setting = Setting::SoundOutTest, .effect = Effect::RestartsNext},
    Control{.kind = Kind::Switch, .label = "Loop Until a Key", .setting = Setting::LoopUntilKey, .effect = Effect::RestartsNext},
    Control{.kind = Kind::Switch, .label = "SCSI Tests", .setting = Setting::ScsiTests, .effect = Effect::RestartsNext},
    Control{.kind = Kind::Switch, .label = "Show ROM Monitor", .setting = Setting::Verbose, .effect = Effect::RestartsNext},
};
/// How long the boot screen's photo stands, as the slider's figure says it:
/// `PRVSLY_BOOT_SCREEN_SECONDS_MIN` to `PRVSLY_BOOT_SCREEN_SECONDS_MAX`
/// seconds, a step each.
constexpr std::array<std::string_view, 10> kBootScreenSeconds{"1 s", "2 s", "3 s", "4 s", "5 s",
                                                              "6 s", "7 s", "8 s", "9 s", "10 s"};
static_assert(kBootScreenSeconds.size() == static_cast<std::size_t>(PRVSLY_BOOT_SCREEN_SECONDS_MAX - PRVSLY_BOOT_SCREEN_SECONDS_MIN + 1),
              "a step for each second the setting takes");
/// Their tick marks: the first, the fifth and the last second.
constexpr std::array<std::string_view, 10> kBootScreenSecondsTicks{"1", "", "", "", "5", "", "", "", "", "10"};

/// Whether the boot screen shows, as a switch, its note under it saying what
/// it shows (`docs/f12-mockup/desk.html`), and how long its photo stands, as
/// a slider that can be used while the switch is on.
constexpr std::array kBootScreen{
    Control{.kind = Kind::Switch, .label = "Custom Boot-Screen", .setting = Setting::BootScreen, .effect = Effect::AfterRestart},
    Control{.kind = Kind::Slider,
            .setting = Setting::BootScreenSeconds,
            .effect = Effect::AfterRestart,
            .options = kBootScreenSeconds,
            .ticks = kBootScreenSecondsTicks,
            .unit = "Duration",
            .enabled = Enabled::BootScreenOn},
};
/// The Startup panel's groups: what the NeXT starts from and its tests side
/// by side, and the boot screen under them.
constexpr std::array kStartupGroups{
    Group{.legend = "Start From", .controls = kStartFrom},
    Group{.legend = "Tests at Power-On", .controls = kTests},
    Group{.legend = "Boot Screen", .controls = kBootScreen},
};

// --- Display ----------------------------------------------------------------

/// The picture's sizes, as the slider's figure says them.
constexpr std::array<std::string_view, 5> kPictureSizes{"80 %", "85 %", "90 %", "95 %", "100 %"};
/// Their tick marks.
constexpr std::array<std::string_view, 5> kPictureSizeTicks{"80", "85", "90", "95", "100"};
/// The display's modes.
constexpr std::array<std::string_view, 4> kResolutions{"Automatic", "1920 × 1080", "1280 × 720", "1024 × 768"};

/// The picture's size as a slider.
constexpr std::array kPictureSize{
    Control{.kind = Kind::Slider,
            .setting = Setting::PictureSize,
            .effect = Effect::AtOnce,
            .options = kPictureSizes,
            .ticks = kPictureSizeTicks,
            .unit = "%"},
};
/// The mode as radio buttons.
constexpr std::array kResolution{
    Control{.kind = Kind::Radio,
            .setting = Setting::Resolution,
            .effect = Effect::AtOnce,
            .options = kResolutions,
            .shown = Shown::ResolutionChoice},
};
/// The Display panel's groups, side by side as the mockup has them: the
/// picture's size and the mode.
constexpr std::array kDisplayGroups{
    Group{.legend = "Picture Size", .controls = kPictureSize},
    Group{.legend = "Resolution", .controls = kResolution},
};

// --- Sound ------------------------------------------------------------------

/// The volumes, off to full, as the slider's figure says them.
constexpr std::array<std::string_view, 11> kVolumes{"Off",  "10 %", "20 %", "30 %", "40 %", "50 %",
                                                    "60 %", "70 %", "80 %", "90 %", "100 %"};
/// Their tick marks: off, half and full.
constexpr std::array<std::string_view, 11> kVolumeTicks{"0", "", "", "", "", "50", "", "", "", "", "100"};
/// Where the sound goes, in the order `OutputValue()` in `menu_settings.hpp`
/// writes them.
constexpr std::array<std::string_view, 4> kOutputs{"Automatic", "USB", "HDMI", "Headphone Jack"};

/// The volume as a slider.
constexpr std::array kVolume{
    Control{.kind = Kind::Slider,
            .setting = Setting::Volume,
            .effect = Effect::AtOnce,
            .options = kVolumes,
            .ticks = kVolumeTicks,
            .unit = "%"},
};
/// The output as radio buttons.
constexpr std::array kOutput{
    Control{.kind = Kind::Radio, .setting = Setting::Output, .effect = Effect::AfterRestart, .options = kOutputs},
};
/// The output that plays now, below the groups, which changes while the
/// panel is open.
constexpr std::array kSoundPlaying{
    Control{.kind = Kind::Reading, .label = "Playing On", .setting = Setting::SoundPlaying},
};
/// The Sound panel's groups.
constexpr std::array kSoundGroups{
    Group{.legend = "Volume", .controls = kVolume},
    Group{.legend = "Output", .controls = kOutput},
    Group{.controls = kSoundPlaying},
};
/// The Sound panel's buttons, left to right.
constexpr std::array kSoundButtons{
    Control{.kind = Kind::Button, .label = "Play NeXT Tone", .effect = Effect::Action, .action = Action::PlayNextTone},
    Control{.kind = Kind::Button, .label = "Play Test Tone", .effect = Effect::Action, .action = Action::PlayTestTone},
};

// --- Keyboard & Mouse -------------------------------------------------------

/// The keyboard layouts the pop-up list offers, each by the name the menu
/// shows, in `input::kLayoutNames`'s order.
constexpr std::array kKeyboardLayouts = Words(input::kLayoutNames, &input::LayoutName::shown);
/// The mouse speeds, slowest to fastest.
constexpr std::array kMouseSpeeds = Words(next::kMouseSpeeds, &next::MouseSpeed::name);
/// Five unmarked ticks, for the mouse speed's slider.
constexpr std::array<std::string_view, 5> kUnmarked{"", "", "", "", ""};

/// The keyboard: the layout every text entry of the menu types with
/// (`PRVSLY_SETTING_KEYBOARD`), and the NeXT's Command and Alternate swapped
/// or not; both take effect at once.
constexpr std::array kKeyboard{
    Control{.kind = Kind::PopUp,
            .label = "Layout",
            .setting = Setting::Keyboard,
            .effect = Effect::AtOnce,
            .options = kKeyboardLayouts},
    Control{.kind = Kind::Switch,
            .label = "Swap Command and Alternate",
            .setting = Setting::SwapCommandAlternate,
            .effect = Effect::AtOnce},
};
/// The mouse's speed, which takes effect at once.
constexpr std::array kMouse{
    Control{.kind = Kind::Slider,
            .setting = Setting::MouseSpeed,
            .effect = Effect::AtOnce,
            .options = kMouseSpeeds,
            .ticks = kUnmarked,
            .unit = "Mouse"},
};
/// The Keyboard & Mouse panel's groups, side by side as the mockup has them.
constexpr std::array kKeyboardMouseGroups{
    Group{.legend = "Keyboard", .controls = kKeyboard},
    Group{.legend = "Mouse", .controls = kMouse},
};

// --- Network ----------------------------------------------------------------

/// How the Pi is connected.
constexpr std::array<std::string_view, 3> kConnections{"Off", "Ethernet", "Wi-Fi"};

/// The time zones the pop-up list offers, each by its city, west to east
/// (`kNamedZones`).
constexpr std::array kTimeZoneCities = Words(kNamedZones, &NamedZone::city);

/// The Pi's address, above the groups.
constexpr std::array kAddress{
    Control{.kind = Kind::Reading, .label = "Address", .setting = Setting::Address},
};
/// The connection as radio buttons.
constexpr std::array kConnection{
    Control{.kind = Kind::Radio, .setting = Setting::Connection, .effect = Effect::AfterRestart, .options = kConnections},
};
/// The time zone, which the pop-up list under the map names by a city and a
/// click on the map chooses too, and whether the emulator points NeXTSTEP at
/// it as the NeXT starts (`PRVSLY_SETTING_TIMEZONE_NEXTSTEP`).
constexpr std::array kTime{
    Control{.kind = Kind::PopUp, .setting = Setting::TimeZone, .effect = Effect::AfterRestart, .options = kTimeZoneCities},
    Control{.kind = Kind::Switch,
            .label = "Apply to NeXTSTEP",
            .setting = Setting::TimeZoneNextstep,
            .effect = Effect::AfterRestart},
};
/// The Wi-Fi networks in reach, the one chosen and the button that looks for them.
constexpr std::array kWifi{
    Control{.kind = Kind::List, .setting = Setting::WifiNetwork, .effect = Effect::AfterRestart},
    Control{.kind = Kind::Entry,
            .label = "Name",
            .setting = Setting::WifiName,
            .effect = Effect::AfterRestart,
            .length_max = kSsidBytesMax},
    Control{.kind = Kind::Entry,
            .label = "Country",
            .setting = Setting::WifiCountry,
            .effect = Effect::AfterRestart,
            .length_max = kWifiCountryBytes},
    Control{.kind = Kind::Entry,
            .label = "Password",
            .setting = Setting::WifiPassword,
            .effect = Effect::AfterRestart,
            .length_max = kWifiPasswordBytesMax},
    Control{.kind = Kind::Button, .label = "Scan", .effect = Effect::Action, .action = Action::ScanWifi},
};
/// The Network panel's groups: the connection and Wi-Fi side by side, the
/// time zone under them across the panel.
constexpr std::array kNetworkGroups{
    Group{.controls = kAddress},
    Group{.legend = "Connection", .controls = kConnection},
    Group{.legend = "Wi-Fi", .controls = kWifi},
    Group{.legend = "Time Zone", .controls = kTime},
};

// --- Administration ---------------------------------------------------------

/// How the admin is reached: the web UI and its address at each start, which
/// Previously takes after it restarts, and UTCP, which it takes at once.
constexpr std::array kRemoteControl{
    Control{.kind = Kind::Switch, .label = "Activate Web UI", .setting = Setting::WebUi, .effect = Effect::AfterRestart},
    Control{.kind = Kind::Switch,
            .label = "Show Address at Start",
            .setting = Setting::AdminAddress,
            .effect = Effect::AfterRestart},
    Control{.kind = Kind::Switch, .label = "UTCP", .setting = Setting::Utcp, .effect = Effect::AtOnce},
};
/// The admin password typed twice, each entry bounded as the admin bounds a
/// password, and the button that sets it, which asks first. The entries hold
/// no setting, so a change of them does nothing until the button is pressed.
constexpr std::array kAdminPassword{
    Control{.kind = Kind::Entry,
            .label = "New Password",
            .setting = Setting::AdminPassword,
            .length_max = admin::kPasswordBytesMax,
            .code_points_max = admin::kPasswordLongest},
    Control{.kind = Kind::Entry,
            .label = "Repeat Password",
            .setting = Setting::AdminPasswordAgain,
            .length_max = admin::kPasswordBytesMax,
            .code_points_max = admin::kPasswordLongest},
    Control{.kind = Kind::Button, .label = "Set Password...", .effect = Effect::Action, .action = Action::SetAdminPassword,
            .enabled = Enabled::AdminPasswordLength},
};
/// The Administration panel's groups, side by side as the mockup has them:
/// the remote control and the admin password.
constexpr std::array kAdministrationGroups{
    Group{.legend = "Remote Control", .controls = kRemoteControl},
    Group{.legend = "Admin Password", .controls = kAdminPassword},
};

// --- Cooling ----------------------------------------------------------------

/// How the fan runs, in `FanMode`'s order: always on, its speed holding the
/// target temperature, or full at the switch-on temperature and off at the
/// switch-off one.
constexpr std::array<std::string_view, 2> kFanModes{"Hold Temperature", "On/Off"};
static_assert(static_cast<int>(FanMode::Hold) == 0 && static_cast<int>(FanMode::OnOff) == 1,
              "the radio buttons in FanMode's order");
/// The temperatures the target and the switch-on temperature take, as their
/// sliders' figures say them: `PRVSLY_FAN_TEMP_MIN` to `PRVSLY_FAN_TEMP_MAX`
/// degrees Celsius, a step each `PRVSLY_FAN_TEMP_STEP`.
constexpr std::array<std::string_view, 9> kFanTemps{"40 °C", "45 °C", "50 °C", "55 °C", "60 °C",
                                                    "65 °C", "70 °C", "75 °C", "80 °C"};
static_assert(static_cast<int>(kFanTemps.size()) == ((PRVSLY_FAN_TEMP_MAX - PRVSLY_FAN_TEMP_MIN) / PRVSLY_FAN_TEMP_STEP) + 1,
              "a step for each temperature the setting takes");
/// Their tick marks: the lowest, the middle and the highest.
constexpr std::array<std::string_view, 9> kFanTempTicks{"40", "", "", "", "60", "", "", "", "80"};
/// The temperatures the switch-off temperature takes, as its slider's figure
/// says them: `PRVSLY_FAN_OFF_TEMP_MIN` to `PRVSLY_FAN_OFF_TEMP_MAX` degrees
/// Celsius, a step each `PRVSLY_FAN_TEMP_STEP`.
constexpr std::array<std::string_view, 9> kFanOffTemps{"35 °C", "40 °C", "45 °C", "50 °C", "55 °C",
                                                       "60 °C", "65 °C", "70 °C", "75 °C"};
static_assert(static_cast<int>(kFanOffTemps.size()) ==
                  ((PRVSLY_FAN_OFF_TEMP_MAX - PRVSLY_FAN_OFF_TEMP_MIN) / PRVSLY_FAN_TEMP_STEP) + 1,
              "a step for each temperature the setting takes");
/// Their tick marks: the lowest, the middle and the highest.
constexpr std::array<std::string_view, 9> kFanOffTempTicks{"35", "", "", "", "55", "", "", "", "75"};

/// How the fan runs as radio buttons, and its temperatures as sliders, each
/// usable in the mode that reads it. The Pi takes every change at once.
constexpr std::array kFan{
    Control{.kind = Kind::Radio, .setting = Setting::Fan, .effect = Effect::AtOnce, .options = kFanModes},
    Control{.kind = Kind::Slider,
            .setting = Setting::FanTarget,
            .effect = Effect::AtOnce,
            .options = kFanTemps,
            .ticks = kFanTempTicks,
            .unit = "Target",
            .enabled = Enabled::FanHold},
    Control{.kind = Kind::Slider,
            .setting = Setting::FanOnTemp,
            .effect = Effect::AtOnce,
            .options = kFanTemps,
            .ticks = kFanTempTicks,
            .unit = "On at",
            .enabled = Enabled::FanOnOff},
    Control{.kind = Kind::Slider,
            .setting = Setting::FanOffTemp,
            .effect = Effect::AtOnce,
            .options = kFanOffTemps,
            .ticks = kFanOffTempTicks,
            .unit = "Off at",
            .enabled = Enabled::FanOnOff},
};
/// The Cooling panel's one group, the fan.
constexpr std::array kCoolingGroups{
    Group{.legend = "Fan", .controls = kFan},
};

// --- The panels, the menu and its questions ---------------------------------

/// Choices for the unallocated tail.
constexpr std::array<std::string_view, 3> kEmmcModes{"Disk Images (FAT32)", "One NeXT Disk", "Multiple NeXT Disks"};
/// Guest capacities in the order of emmc::sizes.
constexpr std::array<std::string_view, 3> kEmmcSizes{"512 MiB", "1,024 MiB", "2,047 MiB"};
/// Counts for multiple disks.
constexpr std::array<std::string_view, 6> kEmmcCounts{"2", "3", "4", "5", "6", "7"};
/// Device geometry readings.
constexpr std::array kCapacity{Control{.label = "Capacity", .setting = Setting::EmmcCapacity},
                               Control{.label = "Previously", .setting = Setting::EmmcStart},
                               Control{.label = "Unallocated", .setting = Setting::EmmcFree}};
/// Choice of data partition type.
constexpr std::array kUse{
    Control{.kind = Kind::Radio, .setting = Setting::EmmcMode, .options = kEmmcModes, .enabled = Enabled::CanChoose}};
/// Native disk options and resulting allocation.
constexpr std::array kPreview{Control{.kind = Kind::PopUp,
                                      .label = "Disk Size",
                                      .setting = Setting::EmmcSize,
                                      .options = kEmmcSizes,
                                      .shown = Shown::Native,
                                      .enabled = Enabled::CanChoose},
                              Control{.kind = Kind::PopUp,
                                      .label = "Number of Disks",
                                      .setting = Setting::EmmcCount,
                                      .options = kEmmcCounts,
                                      .shown = Shown::Multiple,
                                      .enabled = Enabled::CanChoose},
                              Control{.label = "SCSI Disks", .setting = Setting::EmmcIds, .shown = Shown::Native},
                              Control{.label = "Allocated", .setting = Setting::EmmcUsed},
                              Control{.label = "Remaining", .setting = Setting::EmmcLeft}};
/// Sections of the eMMC panel.
constexpr std::array kEmmcGroups{Group{.legend = "eMMC", .controls = kCapacity},
                                 Group{.legend = "Use Unallocated Space", .controls = kUse},
                                 Group{.legend = "Preview", .controls = kPreview}};
/// Close or request confirmation.
constexpr std::array kEmmcButtons{
    Control{.kind = Kind::Button, .label = "Cancel", .effect = Effect::Action, .action = Action::CancelEmmc},
    Control{.kind = Kind::Button,
            .label = "Apply...",
            .effect = Effect::Action,
            .action = Action::ApplyEmmc,
            .enabled = Enabled::CanApply}};

/// The panels in stable ID order.
constexpr std::array kPanels{
    Panel{.id = PanelId::Info, .title = "Info", .groups = kInfoGroups},
    Panel{.id = PanelId::Disks, .title = "Disks", .groups = kDisksGroups, .buttons = kDisksButtons},
    Panel{.id = PanelId::Machine, .title = "Machine", .groups = kMachineGroups},
    Panel{.id = PanelId::Startup, .title = "Startup", .groups = kStartupGroups},
    Panel{.id = PanelId::Display, .title = "Display", .groups = kDisplayGroups},
    Panel{.id = PanelId::Sound, .title = "Sound", .groups = kSoundGroups, .buttons = kSoundButtons},
    Panel{.id = PanelId::KeyboardMouse, .title = "Keyboard & Mouse", .groups = kKeyboardMouseGroups},
    Panel{.id = PanelId::Network, .title = "Network", .groups = kNetworkGroups},
    Panel{.id = PanelId::Administration, .title = "Administration", .groups = kAdministrationGroups},
    Panel{.id = PanelId::Cooling, .title = "Cooling", .groups = kCoolingGroups},
    Panel{.id = PanelId::Emmc, .title = "eMMC-Memory", .groups = kEmmcGroups, .buttons = kEmmcButtons},
};
static_assert(kPanels.size() == kPanelCount, "a panel for each PanelId, in its order");

/// The menu's entries, from the top.
constexpr std::array kEntries{
    Entry{.label = "Info...", .opens = PanelId::Info},
    Entry{.label = "Administration...", .opens = PanelId::Administration},
    Entry{.label = "Cooling...", .opens = PanelId::Cooling, .shown = Shown::FanConnector},
    Entry{.label = "Disks...", .opens = PanelId::Disks},
    Entry{.label = "Display...", .opens = PanelId::Display},
    Entry{.label = "eMMC-Memory...", .opens = PanelId::Emmc, .shown = Shown::Embedded},
    Entry{.label = "Keyboard & Mouse...", .opens = PanelId::KeyboardMouse},
    Entry{.label = "Machine...", .opens = PanelId::Machine},
    Entry{.label = "Network...", .opens = PanelId::Network},
    Entry{.label = "Sound...", .opens = PanelId::Sound},
    Entry{.label = "Startup...", .opens = PanelId::Startup},
    Entry{.label = "Restart NeXT", .action = Action::RestartNext},
    Entry{.label = "Restart Previously", .action = Action::RestartPreviously},
    Entry{.label = "Power Off", .action = Action::PowerOff},
    Entry{.label = "Hide", .action = Action::Hide},
};
static_assert(kEntries.size() == kEntryCount, "an entry for each panel and each of the entries that act");

}  // namespace

std::span<const Entry> Entries() { return kEntries; }

std::span<const Panel> Panels() { return kPanels; }

const Panel &PanelOf(PanelId id) { return At(std::span{kPanels}, static_cast<std::size_t>(id)); }

const Control *ControlOf(PanelId panel, Setting setting) {
  const Control *found = nullptr;
  for (const Group &group : PanelOf(panel).groups) {
    for (const Control &control : group.controls) {
      if (control.setting == setting && (found == nullptr || control.kind != Kind::Reading)) {
        found = &control;
      }
    }
  }
  return found;
}

std::span<const std::string_view> DriveNames() { return kDrives; }

}  // namespace prvsly::f12
