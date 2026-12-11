//
// menu_structure_test.cpp
//
// Tests the Cockpit's structure (interface/f12/menu_structure.hpp) against
// the approved mockup (docs/f12-mockup/desk.html) and Previous's own effects
// (change.c): the entries in order, each panel opened by one entry, the
// Cooling entry only on a board with a fan connector,
// every value changed in one place and each change's effect, the choices
// each control offers, when a control is disabled, and which disk the NeXT
// starts from.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/f12/menu_structure.hpp"

#include "core/network/time_zone_table.hpp"
#include "core/next/next_choices.hpp"
#include "core/settings/settings.h"
#include "core/testing/check.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace {

namespace f12 = prvsly::f12;
using prvsly::test::Check;

constexpr const char *kName = "cockpit structure";

/**
 * @brief Calls a function for every control of every panel.
 * @param visit Called as `visit(panel, control)`.
 */
template <typename Visit>
void EachControl(Visit visit) {
  for (const f12::Panel &panel : f12::Panels()) {
    for (const f12::Group &group : panel.groups) {
      for (const f12::Control &control : group.controls) {
        visit(panel, control);
      }
    }
    for (const f12::Control &button : panel.buttons) {
      visit(panel, button);
    }
  }
}

/**
 * @brief The one control that changes a value.
 * @param setting The value.
 * @return The control that isn't a reading and changes it; none if none or
 *         more than one does.
 */
std::optional<f12::Control> Changing(f12::Setting setting) {
  std::optional<f12::Control> found;
  int count = 0;
  EachControl([&](const f12::Panel &, const f12::Control &control) {
    if (control.setting == setting && control.kind != f12::Kind::Reading) {
      found = control;
      count++;
    }
  });
  return count == 1 ? found : std::nullopt;
}

/// The place of the menu's first entry that acts, Restart NeXT: `10`, after the ten that open a panel.
constexpr std::size_t kFirstActing = 10;
/// The place of its last entry, Hide: `13`.
constexpr std::size_t kLastEntry = 13;

/** @brief The menu's entries in the mockup's order, Administration... and Cooling... between Network... and Restart NeXT. */
void TestEntries() {
  constexpr std::array<std::string_view, 14> kLabels{"Info...",           "Disks...",          "Machine...",
                                                     "Startup...",        "Display...",        "Sound...",
                                                     "Keyboard & Mouse...", "Network...",      "Administration...",
                                                     "Cooling...",        "Restart NeXT",      "Restart Previously",
                                                     "Power Off",         "Hide"};
  const auto entries = f12::Entries();
  Check(entries.size() == kLabels.size() &&
            std::ranges::equal(entries, kLabels, {}, &f12::Entry::label),
        kName, "fourteen entries, as the mockup has them");
  bool panels_in_order = true;
  for (std::size_t at = 0; at < f12::Panels().size(); at++) {
    panels_in_order = panels_in_order && entries[at].opens == f12::Panels()[at].id &&
                      f12::PanelOf(f12::Panels()[at].id).id == f12::Panels()[at].id;
  }
  Check(f12::Panels().size() == kFirstActing && panels_in_order && entries[kFirstActing - 1].opens == f12::PanelId::Cooling,
        kName, "the first ten open the ten panels, in order, Cooling the last of them");
  const auto only_cooling_hides = [](const f12::Entry &entry) {
    return entry.shown == (entry.opens == f12::PanelId::Cooling ? f12::Shown::FanConnector : f12::Shown::Always);
  };
  Check(std::ranges::all_of(entries, only_cooling_hides), kName,
        "the Cooling entry stands only on a board with a fan connector, every other always");
  Check(entries[kFirstActing].action == f12::Action::RestartNext && entries[kFirstActing + 1].action == f12::Action::RestartPreviously &&
            entries[kFirstActing + 2].action == f12::Action::PowerOff && entries[kLastEntry].action == f12::Action::Hide &&
            !entries[kFirstActing].opens && !entries[kLastEntry].opens,
        kName, "and the last four act");
}

/**
 * @brief The groups of a panel, by their legends.
 * @param id The panel.
 * @param legend The legend; empty for a group shown without a frame.
 * @return The first group with that legend; none where the panel has none.
 */
std::optional<f12::Group> GroupOf(f12::PanelId id, std::string_view legend) {
  for (const f12::Group &group : f12::PanelOf(id).groups) {
    if (group.legend == legend) {
      return group;
    }
  }
  return std::nullopt;
}

/** @brief The Administration panel's Remote Control group holds the three switches the admin is reached by. */
void TestRemoteControl() {
  const f12::Panel &administration = f12::PanelOf(f12::PanelId::Administration);
  const std::optional<f12::Group> remote = GroupOf(f12::PanelId::Administration, "Remote Control");
  Check(administration.title == "Administration" && administration.buttons.empty() && remote && remote->controls.size() == 3 &&
            std::ranges::all_of(remote->controls, [](const f12::Control &control) { return control.kind == f12::Kind::Switch; }),
        kName, "the Administration panel's Remote Control group holds three switches and the panel no buttons along its foot");
  Check(remote && remote->controls[0].setting == f12::Setting::WebUi && remote->controls[0].label == "Activate Web UI" &&
            remote->controls[0].effect == f12::Effect::AfterRestart && remote->controls[1].setting == f12::Setting::AdminAddress &&
            remote->controls[1].label == "Show Address at Start" && remote->controls[1].effect == f12::Effect::AfterRestart &&
            remote->controls[2].setting == f12::Setting::Utcp && remote->controls[2].label == "UTCP" &&
            remote->controls[2].effect == f12::Effect::AtOnce,
        kName, "Activate Web UI and Show Address at Start after a restart, then UTCP at once, one under the other");
}

/** @brief The Administration panel's Admin Password group: two bounded entries and the button that sets the password. */
void TestAdminPassword() {
  const std::optional<f12::Group> password = GroupOf(f12::PanelId::Administration, "Admin Password");
  Check(password && password->controls.size() == 3, kName, "the Admin Password group holds two entries and a button");
  if (!password || password->controls.size() != 3) {
    return;
  }
  const f12::Control &first = password->controls[0];
  const f12::Control &again = password->controls[1];
  const f12::Control &set = password->controls[2];
  Check(first.kind == f12::Kind::Entry && first.setting == f12::Setting::AdminPassword && first.label == "New Password" &&
            first.effect == f12::Effect::None && first.length_max == prvsly::admin::kPasswordBytesMax &&
            first.code_points_max == prvsly::admin::kPasswordLongest,
        kName, "New Password takes the admin's most code points, bounded to their widest UTF-8");
  Check(again.kind == f12::Kind::Entry && again.setting == f12::Setting::AdminPasswordAgain && again.label == "Repeat Password" &&
            again.effect == f12::Effect::None && again.length_max == prvsly::admin::kPasswordBytesMax &&
            again.code_points_max == prvsly::admin::kPasswordLongest,
        kName, "Repeat Password takes the same");
  Check(set.kind == f12::Kind::Button && set.label == "Set Password..." && set.action == f12::Action::SetAdminPassword &&
            set.effect == f12::Effect::Action && set.enabled == f12::Enabled::AdminPasswordLength,
        kName, "and Set Password... does it once both entries are long enough");
  Check(f12::kTextMax == prvsly::admin::kPasswordBytesMax, kName, "an entry's text holds the longest admin password");
}

/** @brief The Cooling panel's Fan group: how the fan runs, the temperature it holds and the two it switches at, all at once. */
void TestCooling() {
  constexpr std::size_t kControls = 4;
  const f12::Panel &cooling = f12::PanelOf(f12::PanelId::Cooling);
  const std::optional<f12::Group> fan = GroupOf(f12::PanelId::Cooling, "Fan");
  Check(cooling.title == "Cooling" && cooling.groups.size() == 1 && cooling.buttons.empty() && fan && fan->controls.size() == kControls,
        kName, "the Cooling panel holds the Fan group alone, four controls, and no buttons along its foot");
  if (!fan || fan->controls.size() != kControls) {
    return;
  }
  const f12::Control &mode = fan->controls[0];
  const f12::Control &target = fan->controls[1];
  const f12::Control &on = fan->controls[2];
  const f12::Control &off = fan->controls[3];
  constexpr std::array<std::string_view, 2> kModes{"Hold Temperature", "On/Off"};
  Check(mode.kind == f12::Kind::Radio && mode.setting == f12::Setting::Fan && mode.effect == f12::Effect::AtOnce &&
            std::ranges::equal(mode.options, kModes),
        kName, "Hold Temperature or On/Off, as radio buttons, at once");
  constexpr std::size_t kSteps = ((PRVSLY_FAN_TEMP_MAX - PRVSLY_FAN_TEMP_MIN) / PRVSLY_FAN_TEMP_STEP) + 1;
  const auto slider = [](const f12::Control &control, f12::Setting setting, std::string_view unit, f12::Enabled enabled,
                         std::string_view lowest, std::string_view highest) {
    return control.kind == f12::Kind::Slider && control.setting == setting && control.effect == f12::Effect::AtOnce &&
           control.options.size() == kSteps && control.options.front() == lowest && control.options.back() == highest &&
           control.unit == unit && control.enabled == enabled;
  };
  Check(slider(target, f12::Setting::FanTarget, "Target", f12::Enabled::FanHold, "40 °C", "80 °C"), kName,
        "the target, a slider from 40 °C to 80 °C in steps of 5 °C, usable while the fan holds a temperature");
  Check(slider(on, f12::Setting::FanOnTemp, "On at", f12::Enabled::FanOnOff, "40 °C", "80 °C") &&
            slider(off, f12::Setting::FanOffTemp, "Off at", f12::Enabled::FanOnOff, "35 °C", "75 °C"),
        kName, "On from 40 °C to 80 °C and Off from 35 °C to 75 °C, usable while the fan switches on and off");
}

/** @brief The Network panel keeps the address, Connection, Wi-Fi and the time zone with its switch for NeXTSTEP, and none of the switches that moved. */
void TestNetworkGroups() {
  const f12::Panel &network = f12::PanelOf(f12::PanelId::Network);
  constexpr std::array<std::string_view, 4> kLegends{"", "Connection", "Wi-Fi", "Time Zone"};
  Check(std::ranges::equal(network.groups, kLegends, {}, &f12::Group::legend), kName,
        "the Network panel's groups: the address, Connection, Wi-Fi and Time Zone");
  const std::optional<f12::Group> time = GroupOf(f12::PanelId::Network, "Time Zone");
  Check(time && time->controls.size() == 2 && time->controls[0].setting == f12::Setting::TimeZone &&
            time->controls[1].kind == f12::Kind::Switch && time->controls[1].setting == f12::Setting::TimeZoneNextstep &&
            time->controls[1].label == "Apply to NeXTSTEP",
        kName, "Time Zone holds the time zone, and under it the switch that applies it to NeXTSTEP");
  bool moved = true;
  for (const f12::Group &group : network.groups) {
    moved = moved && std::ranges::none_of(group.controls, [](const f12::Control &control) {
              return control.setting == f12::Setting::WebUi || control.setting == f12::Setting::AdminAddress ||
                     control.setting == f12::Setting::Utcp;
            });
  }
  Check(moved, kName, "the web UI, its address and UTCP are switched in the Administration panel, not here");
  const std::optional<f12::Control> wifi_password = Changing(f12::Setting::WifiPassword);
  Check(wifi_password && wifi_password->length_max == prvsly::kWifiPasswordBytesMax && wifi_password->code_points_max == 0, kName,
        "the Wi-Fi password keeps its 63 bytes");
}

void TestOnePlaceEach() {
  bool once = true;
  for (std::size_t value = static_cast<std::size_t>(f12::Setting::Machine); value < f12::kSettings; value++) {
    const auto setting = static_cast<f12::Setting>(value);
    // The machine is a reading too: the board and its model choose it.
    const bool reading_only = setting == f12::Setting::Machine || setting == f12::Setting::Product || setting == f12::Setting::Version || setting == f12::Setting::Speed ||
                              setting == f12::Setting::Display || setting == f12::Setting::Address ||
                              setting == f12::Setting::Board || setting == f12::Setting::CockpitVersion || setting == f12::Setting::DriveDisk ||
                              setting == f12::Setting::SoundPlaying || setting == f12::Setting::DimensionProcessor ||
                              (value >= static_cast<std::size_t>(f12::Setting::ArmClock) && value <= static_cast<std::size_t>(f12::Setting::EmulatorActivity));
    once = once && (reading_only || Changing(setting).has_value());
  }
  Check(once, kName, "every value the menu changes is changed by exactly one control");

  bool consistent = true;
  EachControl([&](const f12::Panel &, const f12::Control &control) {
    const bool button = control.kind == f12::Kind::Button;
    consistent = consistent && button == (control.action != f12::Action::None) &&
                 button == (control.effect == f12::Effect::Action) &&
                 (control.kind != f12::Kind::Reading || control.effect == f12::Effect::None);
  });
  Check(consistent, kName, "buttons act, readings change nothing");
}

void TestEffects() {
  const auto effect = [](f12::Setting setting) {
    const std::optional<f12::Control> control = Changing(setting);
    return control ? control->effect : f12::Effect::None;
  };
  Check(effect(f12::Setting::Model) == f12::Effect::RestartsNext && effect(f12::Setting::Variant) == f12::Effect::RestartsNext &&
            effect(f12::Setting::Rom) == f12::Effect::Action &&
            effect(f12::Setting::Memory) == f12::Effect::RestartsNext &&
            effect(f12::Setting::VariableSpeed) == f12::Effect::RestartsNext,
        kName, "machine, memory and variable speed restart the NeXT, a ROM is chosen by a button");
  Check(effect(f12::Setting::Dimension) == f12::Effect::RestartsNext &&
            effect(f12::Setting::DimensionMemory) == f12::Effect::RestartsNext &&
            effect(f12::Setting::DimensionRom) == f12::Effect::Action,
        kName, "the NeXTdimension and its memory restart the NeXT, its ROM is chosen by its own button");
  Check(effect(f12::Setting::SwapCommandAlternate) == f12::Effect::AtOnce &&
            effect(f12::Setting::MouseSpeed) == f12::Effect::AtOnce &&
            effect(f12::Setting::EthernetConnected) == f12::Effect::AtOnce,
        kName, "the keys, the mouse and the NeXT's Ethernet at once");
  Check(effect(f12::Setting::StartFrom) == f12::Effect::RestartsNext &&
            effect(f12::Setting::ShowDisplay) == f12::Effect::RestartsNext,
        kName, "every startup choice restarts the NeXT");
  Check(effect(f12::Setting::PictureSize) == f12::Effect::AtOnce && effect(f12::Setting::Resolution) == f12::Effect::AtOnce &&
            effect(f12::Setting::Volume) == f12::Effect::AtOnce && effect(f12::Setting::Output) == f12::Effect::AfterRestart,
        kName, "picture, mode and volume at once, the sound's output after a restart");
  Check(effect(f12::Setting::BootScreen) == f12::Effect::AfterRestart &&
            effect(f12::Setting::BootScreenSeconds) == f12::Effect::AfterRestart,
        kName, "the boot screen and how long it stands at the next start");
  Check(effect(f12::Setting::Connection) == f12::Effect::AfterRestart && effect(f12::Setting::TimeZone) == f12::Effect::AfterRestart &&
            effect(f12::Setting::TimeZoneNextstep) == f12::Effect::AfterRestart &&
            effect(f12::Setting::WifiPassword) == f12::Effect::AfterRestart,
        kName, "the network after a restart");
  Check(effect(f12::Setting::DriveKind) == f12::Effect::RestartsNext &&
            effect(f12::Setting::DriveConnected) == f12::Effect::RestartsNext &&
            effect(f12::Setting::WriteProtected) == f12::Effect::RestartsNextForHardDisk &&
            effect(f12::Setting::Drive) == f12::Effect::None,
        kName, "a drive's kind and connection restart the NeXT, protection only for a hard disk");
}

void TestChoices() {
  const auto options = [](f12::Setting setting) {
    const std::optional<f12::Control> control = Changing(setting);
    return control ? control->options.size() : 0;
  };
  Check(options(f12::Setting::Model) == 3 && options(f12::Setting::Variant) == 4 && options(f12::Setting::Memory) == 5 &&
            options(f12::Setting::MouseSpeed) == 5,
        kName, "three boards in four models, five memory sizes, five mouse speeds");
  Check(options(f12::Setting::DimensionMemory) == 4, kName, "the NeXTdimension offers 4, 16, 32 and 64 MB");
  Check(options(f12::Setting::StartFrom) == 5 && options(f12::Setting::PictureSize) == 5 &&
            options(f12::Setting::Resolution) == 4 && options(f12::Setting::Volume) == 11 &&
            options(f12::Setting::Output) == 4 && options(f12::Setting::Connection) == 3 &&
            options(f12::Setting::TimeZone) == prvsly::kNamedZones.size() && options(f12::Setting::Drive) == 10,
        kName, "five start devices, five picture sizes, four modes, eleven volumes, four outputs, three connections, "
               "a city for each named time zone and ten drives");
  const std::optional<f12::Control> boot = Changing(f12::Setting::BootScreen);
  Check(boot && boot->kind == f12::Kind::Switch && options(f12::Setting::BootScreen) == 0, kName,
        "the boot screen is a switch, on or off");
  const std::optional<f12::Control> seconds = Changing(f12::Setting::BootScreenSeconds);
  Check(seconds && seconds->kind == f12::Kind::Slider && seconds->options.front() == "1 s" && seconds->options.back() == "10 s",
        kName, "how long it stands is a slider from 1 s to 10 s");
  bool startup_holds_it = false;
  for (const f12::Group &group : f12::PanelOf(f12::PanelId::Startup).groups) {
    startup_holds_it = startup_holds_it || (group.legend == "Boot Screen" && group.controls.size() == 2 &&
                                            group.controls.front().setting == f12::Setting::BootScreen &&
                                            group.controls.back().setting == f12::Setting::BootScreenSeconds);
  }
  Check(startup_holds_it, kName, "both stand in the Startup panel's Boot Screen group");
  const std::optional<f12::Control> zone = Changing(f12::Setting::TimeZone);
  Check(zone && zone->kind == f12::Kind::PopUp && zone->options.front() == prvsly::kNamedZones.front().city &&
            zone->options[prvsly::kUtcZone] == prvsly::kNamedZones.at(prvsly::kUtcZone).city &&
            zone->options.back() == prvsly::kNamedZones.back().city,
        kName, "the time zone is a pop-up list of the named zones' cities");
  bool sliders = true;
  EachControl([&](const f12::Panel &, const f12::Control &control) {
    sliders = sliders && (control.kind == f12::Kind::Slider) == (control.ticks.size() == control.options.size() &&
                                                                 !control.ticks.empty());
  });
  Check(sliders, kName, "every slider has a tick for each step, and nothing else has ticks");
  Check(f12::IsScsiDrive(6) && !f12::IsScsiDrive(7), kName, "seven SCSI targets first");
}

/** @brief The Administration panel offers an immediate UTCP switch in every build. */
void TestUtcpSwitch() {
  const std::optional<f12::Control> control = Changing(f12::Setting::Utcp);
  Check(control && control->kind == f12::Kind::Switch && control->label == "UTCP" && control->effect == f12::Effect::AtOnce, kName,
        "UTCP is a switch whose change takes effect at once");
  f12::PanelId found = f12::PanelId::Info;
  EachControl([&](const f12::Panel &panel, const f12::Control &each) {
    if (each.setting == f12::Setting::Utcp) {
      found = panel.id;
    }
  });
  Check(found == f12::PanelId::Administration, kName, "it stands in the Administration panel");
}

void TestShown() {
  const std::optional<f12::Control> kind = Changing(f12::Setting::DriveKind);
  const std::optional<f12::Control> connected = Changing(f12::Setting::DriveConnected);
  const std::optional<f12::Control> resolution = Changing(f12::Setting::Resolution);
  const std::optional<f12::Control> dimension = Changing(f12::Setting::Dimension);
  Check(kind && kind->shown == f12::Shown::ScsiDrive && connected && connected->shown == f12::Shown::OtherDrive &&
            resolution && resolution->shown == f12::Shown::ResolutionChoice && dimension && dimension->shown == f12::Shown::Cube,
        kName, "a SCSI target's kind, another drive's connection, the resolution where it applies, the NeXTdimension on a cube");
}

void TestEnabled() {
  bool only_the_expected = true;
  EachControl([&](const f12::Panel &, const f12::Control &control) {
    const bool disk_buttons = control.kind == f12::Kind::Button && (control.action == f12::Action::Eject || control.action == f12::Action::NewBlankDisk);
    const bool protection = control.setting == f12::Setting::WriteProtected;
    const bool boot_seconds = control.setting == f12::Setting::BootScreenSeconds;
    const bool fan_temps = control.setting == f12::Setting::FanTarget || control.setting == f12::Setting::FanOnTemp ||
                           control.setting == f12::Setting::FanOffTemp;
    const bool cpu_clock = control.setting == f12::Setting::CpuClock;
    const bool set_password = control.kind == f12::Kind::Button && control.action == f12::Action::SetAdminPassword;
    only_the_expected = only_the_expected && (control.enabled == f12::Enabled::Always) !=
                                                 (disk_buttons || protection || boot_seconds || fan_temps || cpu_clock || set_password);
  });
  Check(only_the_expected, kName,
        "only Eject, New Blank Disk..., Write Protected, the boot screen's Duration, the fan's temperatures, the CPU clock and Set "
        "Password... name a condition; UTCP is available in every build");
  const std::optional<f12::Control> clock = Changing(f12::Setting::CpuClock);
  Check(clock && clock->enabled == f12::Enabled::FixedSpeed && clock->effect == f12::Effect::RestartsNext, kName,
        "the CPU clock wants a fixed speed and restarts the NeXT");
  const std::optional<f12::Control> protect = Changing(f12::Setting::WriteProtected);
  Check(protect && protect->enabled == f12::Enabled::NotStartDisk, kName, "Write Protected wants a disk other than the one the NeXT starts from");
  const std::optional<f12::Control> seconds = Changing(f12::Setting::BootScreenSeconds);
  Check(seconds && seconds->enabled == f12::Enabled::BootScreenOn, kName, "the boot screen's Duration wants the boot screen on");
  std::optional<f12::Control> eject;
  std::optional<f12::Control> blank;
  EachControl([&](const f12::Panel &, const f12::Control &control) {
    if (control.kind == f12::Kind::Button && control.action == f12::Action::Eject) {
      eject = control;
    } else if (control.kind == f12::Kind::Button && control.action == f12::Action::NewBlankDisk) {
      blank = control;
    }
  });
  Check(eject && eject->enabled == f12::Enabled::DiskInDrive && blank && blank->enabled == f12::Enabled::BlankDiskDrive, kName,
        "Eject wants a disk in the drive, New Blank Disk... a drive it makes disks for");
}

void TestStartDisk() {
  namespace next = prvsly::next;
  constexpr auto kScsiDisk = static_cast<int>(next::StartDeviceOf(next::BootDevice::ScsiDisk));
  constexpr auto kRomMonitor = static_cast<int>(next::StartDeviceOf(next::BootDevice::RomMonitor));
  constexpr auto kOpticalDisk = static_cast<int>(next::StartDeviceOf(next::BootDevice::OpticalDisk));
  constexpr auto kHardDisk = static_cast<int>(next::ScsiKindOf(next::ScsiDevice::HardDisk));
  constexpr auto kCdRom = static_cast<int>(next::ScsiKindOf(next::ScsiDevice::CdRom));
  constexpr auto kNoKind = static_cast<int>(next::ScsiKindOf(next::ScsiDevice::None));
  constexpr auto kTarget = static_cast<int>(next::kStartTarget);
  Check(f12::IsStartDisk(kScsiDisk, kTarget, kHardDisk), kName,
        "a NeXT that starts from the SCSI disk starts from the hard disk in the first SCSI target");
  Check(!f12::IsStartDisk(kRomMonitor, kTarget, kHardDisk) && !f12::IsStartDisk(kOpticalDisk, kTarget, kHardDisk), kName,
        "one that starts from another device starts from no SCSI target");
  Check(!f12::IsStartDisk(kScsiDisk, kTarget + 1, kHardDisk) && !f12::IsStartDisk(kScsiDisk, -1, kHardDisk), kName,
        "nor from another target, nor from no row at all");
  Check(!f12::IsStartDisk(kScsiDisk, kTarget, kCdRom) && !f12::IsStartDisk(kScsiDisk, kTarget, kNoKind), kName,
        "and a first target that is no hard disk is no disk it starts from");
}

}  // namespace

int main() {
  TestEntries();
  TestRemoteControl();
  TestAdminPassword();
  TestCooling();
  TestNetworkGroups();
  TestOnePlaceEach();
  TestEffects();
  TestChoices();
  TestUtcpSwitch();
  TestShown();
  TestEnabled();
  TestStartDisk();
  return prvsly::test::Finish();
}
