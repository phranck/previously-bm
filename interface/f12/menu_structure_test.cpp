//
// menu_structure_test.cpp
//
// Tests the F12 menu's structure (interface/f12/menu_structure.hpp) against
// the approved mockup (docs/f12-mockup/desk.html) and Previous's own effects
// (change.c): the entries in order, each panel opened by one entry,
// every value changed in one place and each change's effect, the choices
// each control offers, when a control is disabled, and which disk the NeXT
// starts from.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/f12/menu_structure.hpp"

#include "core/next/next_choices.hpp"
#include "core/testing/check.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string_view>

namespace {

namespace f12 = prvsly::f12;
using prvsly::test::Check;

constexpr const char *kName = "f12 menu structure";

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

void TestEntries() {
  constexpr std::array<std::string_view, 11> kLabels{"Info...",    "Disks...",     "Machine...",         "Startup...",
                                                     "Display...", "Sound...",     "Network...",         "Restart NeXT",
                                                     "Restart Previously", "Power Off", "Hide"};
  const auto entries = f12::Entries();
  Check(entries.size() == kLabels.size() &&
            std::ranges::equal(entries, kLabels, {}, &f12::Entry::label),
        kName, "eleven entries, as the mockup has them");
  bool panels_in_order = true;
  for (std::size_t at = 0; at < f12::Panels().size(); at++) {
    panels_in_order = panels_in_order && entries[at].opens == f12::Panels()[at].id &&
                      f12::PanelOf(f12::Panels()[at].id).id == f12::Panels()[at].id;
  }
  Check(f12::Panels().size() == 7 && panels_in_order, kName, "the first seven open the seven panels, in order");
  Check(entries[7].action == f12::Action::RestartNext && entries[8].action == f12::Action::RestartPreviously &&
            entries[9].action == f12::Action::PowerOff && entries[10].action == f12::Action::Hide &&
            !entries[7].opens && !entries[10].opens,
        kName, "and the last four act");
}

void TestOnePlaceEach() {
  bool once = true;
  for (std::size_t value = static_cast<std::size_t>(f12::Setting::Machine); value < f12::kSettings; value++) {
    const auto setting = static_cast<f12::Setting>(value);
    // The machine is a reading too: the board and its model choose it.
    const bool reading_only = setting == f12::Setting::Machine || setting == f12::Setting::Version || setting == f12::Setting::Speed ||
                              setting == f12::Setting::Display || setting == f12::Setting::Address ||
                              setting == f12::Setting::Board || setting == f12::Setting::DriveDisk ||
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
            options(f12::Setting::Resolution) == 3 && options(f12::Setting::Volume) == 11 &&
            options(f12::Setting::Output) == 4 && options(f12::Setting::Connection) == 3 &&
            options(f12::Setting::TimeZone) == 27 && options(f12::Setting::Drive) == 10,
        kName, "five start devices, five picture sizes, three modes, eleven volumes, four outputs, three connections, "
               "27 time zones and ten drives");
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
  Check(zone && zone->kind == f12::Kind::Stepper && zone->options.front() == "UTC-12" && zone->options[12] == "UTC" &&
            zone->options.back() == "UTC+14",
        kName, "the time zone steps from UTC-12 through UTC to UTC+14");
  bool sliders = true;
  EachControl([&](const f12::Panel &, const f12::Control &control) {
    sliders = sliders && (control.kind == f12::Kind::Slider) == (control.ticks.size() == control.options.size() &&
                                                                 !control.ticks.empty());
  });
  Check(sliders, kName, "every slider has a tick for each step, and nothing else has ticks");
  Check(f12::IsScsiDrive(6) && !f12::IsScsiDrive(7), kName, "seven SCSI targets first");
}

/** @brief The Network panel offers an immediate UTCP switch in every build. */
void TestUtcpSwitch() {
  const std::optional<f12::Control> control = Changing(f12::Setting::Utcp);
  Check(control && control->kind == f12::Kind::Switch && control->label == "UTCP" && control->effect == f12::Effect::AtOnce, kName,
        "UTCP is a switch whose change takes effect at once");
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
    only_the_expected = only_the_expected && (control.enabled == f12::Enabled::Always) != (disk_buttons || protection || boot_seconds);
  });
  Check(only_the_expected, kName,
        "only Eject, New Blank Disk..., Write Protected and the boot screen's Duration name a condition; UTCP is available in every "
        "build");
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
  TestOnePlaceEach();
  TestEffects();
  TestChoices();
  TestUtcpSwitch();
  TestShown();
  TestEnabled();
  TestStartDisk();
  return prvsly::test::Finish();
}
