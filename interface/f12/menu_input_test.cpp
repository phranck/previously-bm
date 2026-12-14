//
// menu_input_test.cpp
//
// Tests the Cockpit's keyboard (interface/f12/menu_input.hpp) and the
// values it changes (menu_values.hpp): walking the menu, opening a panel and
// going back, Tab through a panel's controls, each kind of control's keys,
// the controls left out for the drive chosen and without the resolution
// choice, the Administration panel's switches and entries, typing into an
// entry up to its length in bytes and in code points, the Cooling entry and
// panel only on a board with a fan connector, an entry cleared, a
// list's chosen row taken again, the questions, Restart NeXT's, Eject's and
// Set Password...'s, whose Return presses nothing and whose Escape is the
// safe answer, Set Password... disabled while an entry is too short and its
// alert where the two differ, the time zone's pop-up list by keys and by the pointer and its
// map, a click on an entry, a control
// or a question's button, several panels open at once with the front one the
// key window whose entry the menu selects, closed by Escape or their close
// buttons, F10 between the key window and the menu, Write Protected withheld from the disk the NeXT starts from, a
// panel opened for a message, and Choose ROM...'s list of the card's ROMs.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/f12/menu_input.hpp"
#include "core/storage/boot_medium.hpp"

#include "core/input/usages.h"
#include "core/network/time_zone_table.hpp"
#include "core/network/wifi_config.hpp"
#include "core/network/wifi_scan.hpp"
#include "core/next/next_blanks.hpp"
#include "core/next/next_choices.hpp"
#include "core/next/next_folder.hpp"
#include "core/settings/settings.h"
#include "core/testing/check.hpp"
#include "interface/f12/test_layout.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace {

namespace f12 = prvsly::f12;
using prvsly::test::Check;

constexpr const char *kName = "cockpit input";
/// The entries' places, as `f12::Entries()` lists them.
constexpr int kDisks = 3;
constexpr int kMachine = 7;          ///< As `kDisks`.
constexpr int kStartup = 10;          ///< As `kDisks`.
constexpr int kDisplay = 4;          ///< As `kDisks`.
constexpr int kKeyboardMouse = 6;    ///< As `kDisks`.
constexpr int kNetwork = 8;          ///< As `kDisks`.
constexpr int kAdministration = 1;   ///< As `kDisks`.
constexpr int kCooling = 2;          ///< As `kDisks`, shown only on a board with a fan connector.
constexpr int kRestartNext = 11;     ///< As `kDisks`.
constexpr int kRestartPreviously = 12;  ///< As `kDisks`.
constexpr int kPowerOff = 13;        ///< As `kDisks`.
constexpr int kHide = 14;            ///< As `kDisks`.
/// A character UTF-8 writes in its widest form, four bytes: U+1F600.
constexpr char32_t kWidest = U'\U0001F600';
/// The first optical drive's row in the Disks panel's list.
constexpr int kOpticalDrive = 7;
/// The Disks panel's row of the SCSI target the NeXT starts from (`next::kStartTarget`).
constexpr auto kStartTarget = static_cast<int>(prvsly::next::kStartTarget);
/// The row of another SCSI target, the one after it.
constexpr int kOtherTarget = kStartTarget + 1;
/// The Startup panel's choices of the SCSI disk and of the ROM monitor.
constexpr auto kStartsFromScsiDisk = static_cast<int>(prvsly::next::StartDeviceOf(prvsly::next::BootDevice::ScsiDisk));
constexpr auto kStartsFromRomMonitor = static_cast<int>(prvsly::next::StartDeviceOf(prvsly::next::BootDevice::RomMonitor));  ///< As `kStartsFromScsiDisk`.
/// A SCSI target's kinds of a hard disk and of a CD-ROM drive, as its radio buttons choose them.
constexpr auto kHardDiskKind = static_cast<int>(prvsly::next::ScsiKindOf(prvsly::next::ScsiDevice::HardDisk));
constexpr auto kCdRomKind = static_cast<int>(prvsly::next::ScsiKindOf(prvsly::next::ScsiDevice::CdRom));  ///< As `kHardDiskKind`.
/// The keys 1 and 2 above the letters, by USB HID usage: `0x1E` and `0x1F`.
constexpr unsigned kKeyOne = 0x1E;
constexpr unsigned kKeyTwo = 0x1F;  ///< As `kKeyOne`.
/// An admin password just long enough, `admin::kPasswordShortest` code
/// points, which enables Set Password... in both entries.
constexpr std::string_view kLongEnough = "12345678";
/// Another one as long, which differs from it in its last character.
constexpr std::string_view kOtherLongEnough = "12345679";
/// One code point too short in both entries, which leaves Set Password... disabled.
constexpr std::string_view kTooShort = "1234567";
/// The Tabs from Activate Web UI to Set Password..., past Show Address at
/// Start, UTCP and the two entries: `5`.
constexpr std::size_t kTabsToSetPassword = 5;

/**
 * @brief Presses a key with no modifier and nothing typed.
 * @param input The menu's input.
 * @param usage The key.
 * @return What it did.
 */
f12::Outcome Press(f12::MenuInput &input, unsigned usage) { return input.Key({.usage = usage}); }

/**
 * @brief Lights an entry and opens it.
 * @param input The menu's input, the menu having the focus.
 * @param entry The entry's place.
 * @return What Return did.
 */
f12::Outcome OpenEntry(f12::MenuInput &input, int entry) {
  for (std::size_t n = 0; n < f12::kEntryCount && input.Lit() != entry; ++n) {
    Press(input, PRVSLY_USAGE_DOWN);
  }
  return Press(input, PRVSLY_USAGE_RETURN);
}

/**
 * @brief Whether an outcome changed one value.
 * @param outcome The outcome.
 * @param setting The value.
 * @return `true` for `Changed` with it.
 */
bool ChangedOf(const f12::Outcome &outcome, f12::Setting setting) {
  return outcome.kind == f12::Outcome::Kind::Changed && outcome.setting == setting;
}

/**
 * @brief Whether an outcome is an action.
 * @param outcome The outcome.
 * @param action The action.
 * @return `true` for `Act` with it.
 */
bool ActOf(const f12::Outcome &outcome, f12::Action action) {
  return outcome.kind == f12::Outcome::Kind::Act && outcome.action == action;
}

void TestMenu() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  Check(input.Where() == f12::Place::Menu && input.Lit() == f12::kNoEntry && !input.KeyPanel(), kName, "the menu has the focus first");
  Press(input, PRVSLY_USAGE_UP);
  Check(input.Lit() == kHide, kName, "the up arrow from the top lights the last entry");
  Check(OpenEntry(input, 0).kind == f12::Outcome::Kind::Moved && input.Where() == f12::Place::Panel &&
            input.KeyPanel() == f12::PanelId::Info && input.Focused() == nullptr,
        kName, "Return opens Info, where nothing takes the focus");
  Check(Press(input, PRVSLY_USAGE_TAB).kind == f12::Outcome::Kind::None, kName, "so Tab does nothing there");
  Press(input, PRVSLY_USAGE_ESCAPE);
  Check(input.Where() == f12::Place::Menu && !input.KeyPanel(), kName, "Escape closes the panel");
  Check(Press(input, PRVSLY_USAGE_ESCAPE).kind == f12::Outcome::Kind::Leave, kName, "and from the menu leaves it");
  input.Open();
  Check(input.Lit() == f12::kNoEntry && OpenEntry(input, kHide).kind == f12::Outcome::Kind::Leave, kName,
        "the menu left without a panel opens again with no entry lit, and Hide leaves");
  OpenEntry(input, kMachine);
  Check(Press(input, PRVSLY_USAGE_F12).kind == f12::Outcome::Kind::Leave, kName, "F12 leaves from a panel too");
  input.Open();
  Press(input, PRVSLY_USAGE_DOWN);
  input.Show(f12::PanelId::Startup);
  Check(input.Where() == f12::Place::Panel && input.KeyPanel() == f12::PanelId::Startup && input.Lit() == kStartup,
        kName, "a panel opened for a message stands beside the menu, its entry lit");
}

void TestReopen() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  Check(input.Where() == f12::Place::Menu && input.Lit() == f12::kNoEntry && !input.KeyPanel(), kName,
        "the menu opens first with no entry lit and no panel");
  Check(Press(input, PRVSLY_USAGE_RETURN).kind == f12::Outcome::Kind::None && !input.KeyPanel(), kName,
        "so Return opens nothing");
  Press(input, PRVSLY_USAGE_DOWN);
  Check(input.Lit() == 0, kName, "and the down arrow lights the first entry");
  OpenEntry(input, kNetwork);
  Press(input, PRVSLY_USAGE_TAB);
  const f12::Control *focused = input.Focused();
  Press(input, PRVSLY_USAGE_F12);
  input.Open();
  Check(input.Where() == f12::Place::Panel && input.KeyPanel() == f12::PanelId::Network && input.Lit() == kNetwork &&
            input.Focused() == focused,
        kName, "a panel open as the menu closed opens again, its entry lit and the focus where it was");
  Press(input, PRVSLY_USAGE_ESCAPE);
  Press(input, PRVSLY_USAGE_ESCAPE);
  input.Open();
  Check(input.Where() == f12::Place::Menu && input.Lit() == f12::kNoEntry && !input.KeyPanel(), kName,
        "a menu left without a panel opens with no entry lit");
  OpenEntry(input, kRestartNext);
  Press(input, PRVSLY_USAGE_F12);
  input.Open();
  Check(!input.Asking() && input.Lit() == f12::kNoEntry, kName, "nor with a question it was asking");
  OpenEntry(input, kDisks);
  values.SetDiskInDrive(true);
  while (input.Focused()->action != f12::Action::Eject) {
    Press(input, PRVSLY_USAGE_TAB);
  }
  Press(input, PRVSLY_USAGE_SPACE);
  Press(input, PRVSLY_USAGE_F12);
  input.Open();
  Check(!input.Asking() && input.Where() == f12::Place::Panel && input.KeyPanel() == f12::PanelId::Disks && input.Lit() == kDisks,
        kName, "a question asked over a panel does not come back, the panel under it does");
}

void TestMachinePanel() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kMachine);
  Check(input.Focused() != nullptr && input.Focused()->setting == f12::Setting::Model, kName,
        "a panel focuses its first control, the shelf of boards");
  Check(ChangedOf(Press(input, PRVSLY_USAGE_RIGHT), f12::Setting::Model) && values.Choice(f12::Setting::Model) == 1,
        kName, "the right arrow chooses the next board");
  Press(input, PRVSLY_USAGE_LEFT);
  Check(Press(input, PRVSLY_USAGE_LEFT).kind == f12::Outcome::Kind::None && values.Choice(f12::Setting::Model) == 0, kName,
        "and the left arrow stops at the first");
  Press(input, PRVSLY_USAGE_TAB);
  Check(input.Focused()->setting == f12::Setting::Variant &&
            ChangedOf(Press(input, PRVSLY_USAGE_DOWN), f12::Setting::Variant) && values.Choice(f12::Setting::Variant) == 1,
        kName, "Tab reaches the models beside the shelf, and the arrows choose one");
  Press(input, PRVSLY_USAGE_TAB);
  Check(input.Focused()->setting == f12::Setting::Dimension && ChangedOf(Press(input, PRVSLY_USAGE_SPACE), f12::Setting::Dimension) &&
            values.On(f12::Setting::Dimension),
        kName, "Tab reaches the NeXTdimension switch on a cube, and Space turns it on");
  Press(input, PRVSLY_USAGE_SPACE);
  Press(input, PRVSLY_USAGE_TAB);
  Check(Press(input, PRVSLY_USAGE_SPACE).kind == f12::Outcome::Kind::Moved && input.Choosing() == f12::Action::ChooseRom, kName,
        "the next Tab reaches Choose ROM..., Space presses it, and its panel opens");
  Check(Press(input, PRVSLY_USAGE_ESCAPE).kind == f12::Outcome::Kind::Moved && input.Where() == f12::Place::Panel, kName,
        "Escape takes the focus back to the Machine panel");
  Press(input, PRVSLY_USAGE_TAB);
  values.SetChoice(f12::Setting::Memory, 4);
  Check(input.Focused()->setting == f12::Setting::Memory && Press(input, PRVSLY_USAGE_RIGHT).kind == f12::Outcome::Kind::None,
        kName, "the memory slider stops at its last step");
  Press(input, PRVSLY_USAGE_TAB);
  const bool ethernet_before = values.On(f12::Setting::EthernetConnected);
  Check(ChangedOf(Press(input, PRVSLY_USAGE_SPACE), f12::Setting::EthernetConnected) &&
            values.On(f12::Setting::EthernetConnected) != ethernet_before,
        kName, "Ethernet Connected follows the memory, and Space turns a switch over");
  input.Key({.usage = PRVSLY_USAGE_TAB, .modifiers = PRVSLY_MODIFIER_LEFT_SHIFT});
  Check(input.Focused()->setting == f12::Setting::Memory, kName, "Shift-Tab walks back");
  Press(input, PRVSLY_USAGE_TAB);
  Press(input, PRVSLY_USAGE_TAB);
  Press(input, PRVSLY_USAGE_TAB);
  Check(input.Focused()->setting == f12::Setting::CpuClock, kName, "the CPU clock comes after Variable Speed");
  values.SetRows(f12::Setting::CpuClock, 2);
  values.SetChoice(f12::Setting::CpuClock, 1);
  Check(Press(input, PRVSLY_USAGE_RIGHT).kind == f12::Outcome::Kind::None && values.Choice(f12::Setting::CpuClock) == 1, kName,
        "the CPU clock stops at the last step the Pi offers");
  values.ClearChoice(f12::Setting::CpuClock);
  Check(ChangedOf(Press(input, PRVSLY_USAGE_LEFT), f12::Setting::CpuClock) &&
            values.Choice(f12::Setting::CpuClock) == static_cast<int>(prvsly::next::kOriginalCpuClock),
        kName, "and with no step chosen an arrow chooses one, Original included");
  Press(input, PRVSLY_USAGE_TAB);
  Check(input.Focused()->setting == f12::Setting::Model, kName, "and Tab wraps from the last control to the first");
}

void TestKeyboardMousePanel() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kKeyboardMouse);
  Check(input.KeyPanel() == f12::PanelId::KeyboardMouse && input.Focused()->setting == f12::Setting::Keyboard, kName,
        "Keyboard & Mouse... opens its panel with the keyboard's layout first");
  Press(input, PRVSLY_USAGE_TAB);
  Check(ChangedOf(Press(input, PRVSLY_USAGE_SPACE), f12::Setting::SwapCommandAlternate) &&
            values.On(f12::Setting::SwapCommandAlternate),
        kName, "Swap Command and Alternate follows the layout");
  Press(input, PRVSLY_USAGE_TAB);
  Check(input.Focused()->setting == f12::Setting::MouseSpeed, kName, "and the mouse's speed comes last");
  Press(input, PRVSLY_USAGE_TAB);
  Check(input.Focused()->setting == f12::Setting::Keyboard, kName, "Tab wraps from the mouse's speed to the layout");
}

void TestShownControls() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kDisks);
  Press(input, PRVSLY_USAGE_TAB);
  Check(input.Focused()->setting == f12::Setting::DriveKind, kName, "a SCSI target's kind follows the list");
  Press(input, PRVSLY_USAGE_ESCAPE);
  values.SetChoice(f12::Setting::Drive, kOpticalDrive);
  OpenEntry(input, kDisks);
  Press(input, PRVSLY_USAGE_TAB);
  Check(input.Focused()->setting == f12::Setting::DriveConnected, kName, "an optical drive's connection in its place");

  const f12::Panel &display = f12::PanelOf(f12::PanelId::Display);
  const std::size_t without = f12::FocusableOf(display, values).count;
  values.SetResolutionChoice(true);
  // The picture's size, and the resolution beside it only where it applies.
  Check(without == 1 && f12::FocusableOf(display, values).count == 2, kName,
        "the resolution only where the resolution setting applies");

  // The Startup panel's Duration slider takes the focus only while the boot
  // screen's switch is on.
  const f12::Panel &startup = f12::PanelOf(f12::PanelId::Startup);
  values.SetOn(f12::Setting::BootScreen, false);
  const std::size_t boot_off = f12::FocusableOf(startup, values).count;
  values.SetOn(f12::Setting::BootScreen, true);
  Check(f12::FocusableOf(startup, values).count == boot_off + 1, kName,
        "the boot screen's Duration only while the boot screen is on");
  bool fits = true;
  for (const f12::Panel &panel : f12::Panels()) {
    fits = fits && f12::FocusableOf(panel, values).count < f12::kMaxFocusable;
  }
  Check(fits, kName, "every panel's controls fit the room kept for them");
  const f12::Panel &machine = f12::PanelOf(f12::PanelId::Machine);
  values.SetChoice(f12::Setting::Model, 0);
  values.SetOn(f12::Setting::Dimension, false);
  const std::size_t cube_without = f12::FocusableOf(machine, values).count;
  values.SetOn(f12::Setting::Dimension, true);
  Check(cube_without == 8 && f12::FocusableOf(machine, values).count == cube_without + 2, kName,
        "a cube's NeXTdimension adds its ROM button and memory slider to the tab order while enabled");
  values.SetOn(f12::Setting::VariableSpeed, true);
  Check(f12::FocusableOf(machine, values).count == cube_without + 1, kName, "Variable Speed takes the CPU clock out of the tab order");
  values.SetOn(f12::Setting::VariableSpeed, false);
  values.SetChoice(f12::Setting::Model, 2);
  Check(!values.On(f12::Setting::Dimension) && f12::FocusableOf(machine, values).count == cube_without - 1, kName,
        "a station offers neither the switch nor the board's controls");
}

void TestEntries() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kNetwork);
  Check(input.Focused()->setting == f12::Setting::Connection, kName, "the Network panel focuses the connection first");
  Press(input, PRVSLY_USAGE_TAB);
  Check(input.Focused()->setting == f12::Setting::WifiNetwork && Press(input, PRVSLY_USAGE_DOWN).kind == f12::Outcome::Kind::None && Press(input, PRVSLY_USAGE_RETURN).kind == f12::Outcome::Kind::None,
        kName, "an empty list of networks takes no arrow and no Return");
  values.SetRows(f12::Setting::WifiNetwork, 3);
  Check(ChangedOf(Press(input, PRVSLY_USAGE_DOWN), f12::Setting::WifiNetwork), kName, "a filled one does");
  Check(ChangedOf(Press(input, PRVSLY_USAGE_RETURN), f12::Setting::WifiNetwork) && ChangedOf(Press(input, PRVSLY_USAGE_SPACE), f12::Setting::WifiNetwork) &&
            values.Choice(f12::Setting::WifiNetwork) == 1,
        kName, "and Return or Space takes its chosen row again, the network the scan has chosen among them");
  Press(input, PRVSLY_USAGE_TAB);
  Check(input.Focused()->setting == f12::Setting::WifiName, kName, "Tab reaches the network's name");
  values.SetText(f12::Setting::WifiName, "");
  input.Key({.usage = kKeyOne, .typed = U'1'});
  Check(ChangedOf(input.Key({.usage = kKeyTwo, .typed = U'2'}), f12::Setting::WifiName) && values.Text(f12::Setting::WifiName) == "12", kName,
        "what is typed goes into the entry");
  Press(input, PRVSLY_USAGE_BACKSPACE);
  Check(values.Text(f12::Setting::WifiName) == "1", kName, "Backspace deletes the last character");
  Press(input, PRVSLY_USAGE_DELETE);
  Check(values.Text(f12::Setting::WifiName).empty(), kName, "Delete empties it");
  for (std::size_t typed = 0; typed <= prvsly::kSsidBytesMax; ++typed) {
    input.Key({.usage = kKeyOne, .typed = U'1'});
  }
  Check(input.Focused()->setting == f12::Setting::WifiName && values.Text(f12::Setting::WifiName).size() == prvsly::kSsidBytesMax, kName,
        "the network's name takes no more than 32 bytes");
  Press(input, PRVSLY_USAGE_RETURN);
  for (std::size_t typed = 0; typed <= prvsly::kWifiCountryBytes; ++typed) {
    input.Key({.usage = kKeyOne, .typed = U'1'});
  }
  Check(input.Focused()->setting == f12::Setting::WifiCountry && values.Text(f12::Setting::WifiCountry).size() == prvsly::kWifiCountryBytes,
        kName, "Return goes on to the country, which takes two letters");
  Press(input, PRVSLY_USAGE_TAB);
  Press(input, PRVSLY_USAGE_TAB);
  Check(input.Focused()->action == f12::Action::ScanWifi, kName, "Tab goes on over the password to Scan");
  Press(input, PRVSLY_USAGE_TAB);
  Check(input.Focused()->setting == f12::Setting::TimeZone && Press(input, PRVSLY_USAGE_DOWN).kind == f12::Outcome::Kind::Moved &&
            input.PopUp() == input.Focused() && Press(input, PRVSLY_USAGE_ESCAPE).kind == f12::Outcome::Kind::Moved && input.PopUp() == nullptr,
        kName, "and from Wi-Fi to the time zone under it, whose list the down arrow brings up and Escape takes away");
  Press(input, PRVSLY_USAGE_TAB);
  const bool zone_applied = values.On(f12::Setting::TimeZoneNextstep);
  Check(input.Focused()->setting == f12::Setting::TimeZoneNextstep && ChangedOf(Press(input, PRVSLY_USAGE_SPACE), f12::Setting::TimeZoneNextstep) &&
            values.On(f12::Setting::TimeZoneNextstep) != zone_applied,
        kName, "Tab goes on to Apply to NeXTSTEP, which Space turns over");
}

/** @brief Administration... opens its panel, whose switches and entries Tab walks in the mockup's order. */
void TestAdministrationPanel() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  Check(OpenEntry(input, kAdministration).kind == f12::Outcome::Kind::Moved && input.KeyPanel() == f12::PanelId::Administration &&
            input.Lit() == kAdministration,
        kName, "Administration..., after Info..., opens its panel");
  const bool web_ui = values.On(f12::Setting::WebUi);
  Check(input.Focused()->setting == f12::Setting::WebUi && ChangedOf(Press(input, PRVSLY_USAGE_SPACE), f12::Setting::WebUi) &&
            values.On(f12::Setting::WebUi) != web_ui,
        kName, "it focuses Activate Web UI first, which Space turns over");
  Press(input, PRVSLY_USAGE_TAB);
  const bool address_shown = values.On(f12::Setting::AdminAddress);
  Check(input.Focused()->setting == f12::Setting::AdminAddress && ChangedOf(Press(input, PRVSLY_USAGE_SPACE), f12::Setting::AdminAddress) &&
            values.On(f12::Setting::AdminAddress) != address_shown,
        kName, "Tab goes on to Show Address at Start, which Space turns over");
  Press(input, PRVSLY_USAGE_TAB);
  const bool utcp_enabled = values.On(f12::Setting::Utcp);
  Check(input.Focused()->setting == f12::Setting::Utcp && ChangedOf(Press(input, PRVSLY_USAGE_SPACE), f12::Setting::Utcp) &&
            values.On(f12::Setting::Utcp) != utcp_enabled,
        kName, "and on to UTCP, which Space turns over");
  Press(input, PRVSLY_USAGE_TAB);
  Check(input.Focused()->setting == f12::Setting::AdminPassword &&
            ChangedOf(input.Key({.usage = kKeyOne, .typed = U'1'}), f12::Setting::AdminPassword) &&
            values.Text(f12::Setting::AdminPassword) == "1",
        kName, "then New Password, which takes what is typed");
  Press(input, PRVSLY_USAGE_RETURN);
  Check(input.Focused()->setting == f12::Setting::AdminPasswordAgain, kName, "Return goes on to Repeat Password");
  Press(input, PRVSLY_USAGE_TAB);
  Check(input.Focused()->setting == f12::Setting::WebUi, kName,
        "and Tab passes Set Password..., disabled while the entries are too short, back to the first");
  values.SetText(f12::Setting::AdminPassword, kLongEnough);
  values.SetText(f12::Setting::AdminPasswordAgain, kLongEnough);
  for (std::size_t step = 0; step < kTabsToSetPassword; ++step) {
    Press(input, PRVSLY_USAGE_TAB);
  }
  Check(input.Focused()->kind == f12::Kind::Button && input.Focused()->action == f12::Action::SetAdminPassword, kName,
        "both entries long enough, Tab reaches Set Password..., the last");
  Press(input, PRVSLY_USAGE_TAB);
  Check(input.Focused()->setting == f12::Setting::WebUi, kName, "from where Tab wraps to the first");
}

/** @brief Cooling... stands in the menu only on a board with a fan connector, and its panel's radio buttons and the sliders of the mode chosen take the keys. */
void TestCoolingPanel() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kAdministration);
  Press(input, PRVSLY_USAGE_ESCAPE);
  Press(input, PRVSLY_USAGE_DOWN);
  Check(input.Lit() == kDisks, kName, "without a fan connector the down arrow goes from Administration... to Disks...");
  input.Show(f12::PanelId::Cooling);
  Check(!input.KeyPanel() && input.Where() == f12::Place::Menu, kName, "and the Cooling panel opens for nothing");
  Check(input.Click({.kind = f12::Target::Kind::Entry, .entry = kCooling}).kind == f12::Outcome::Kind::None && !input.KeyPanel(), kName,
        "nor for a click on its entry");
  values.SetFanChoice(true);
  input.Open();
  Press(input, PRVSLY_USAGE_UP);
  Check(input.Lit() == kHide, kName, "with one the up arrow from the top still lights Hide, the last");
  Check(OpenEntry(input, kCooling).kind == f12::Outcome::Kind::Moved && input.KeyPanel() == f12::PanelId::Cooling &&
            input.Lit() == kCooling,
        kName, "Cooling..., between Administration... and Disks..., opens its panel");
  Check(input.Focused()->setting == f12::Setting::Fan && values.Choice(f12::Setting::Fan) == 0, kName,
        "it focuses the fan's mode first, Hold Temperature");
  Press(input, PRVSLY_USAGE_TAB);
  const int target = values.Choice(f12::Setting::FanTarget);
  Check(input.Focused()->setting == f12::Setting::FanTarget && ChangedOf(Press(input, PRVSLY_USAGE_RIGHT), f12::Setting::FanTarget) &&
            values.Choice(f12::Setting::FanTarget) == target + 1,
        kName, "Tab goes on to the target, which the arrows step");
  Press(input, PRVSLY_USAGE_TAB);
  Check(input.Focused()->setting == f12::Setting::Fan, kName, "and Tab passes over On and Off, disabled, back to the mode");
  Check(ChangedOf(Press(input, PRVSLY_USAGE_DOWN), f12::Setting::Fan) && values.Choice(f12::Setting::Fan) == 1, kName,
        "the arrows choose On/Off");
  Press(input, PRVSLY_USAGE_TAB);
  Check(input.Focused()->setting == f12::Setting::FanOnTemp, kName, "from which Tab passes over the target to On");
  Press(input, PRVSLY_USAGE_TAB);
  Check(input.Focused()->setting == f12::Setting::FanOffTemp, kName, "then to Off");
  Press(input, PRVSLY_USAGE_TAB);
  Check(input.Focused()->setting == f12::Setting::Fan, kName, "and wraps to the mode");
}

void TestText() {
  f12::MenuValues values;
  Check(values.Type(f12::Setting::WifiName, U'ä') && values.Text(f12::Setting::WifiName) == "\xC3\xA4" &&
            values.Erase(f12::Setting::WifiName) && values.Text(f12::Setting::WifiName).empty(),
        kName, "a character beyond ASCII goes in as UTF-8 and comes out whole");
  Check(values.Type(f12::Setting::WifiName, U'\U0001F600') && values.Text(f12::Setting::WifiName).size() == 4, kName,
        "one of four bytes as well");
  Check(!values.Type(f12::Setting::WifiName, U'\t') && !values.Type(f12::Setting::WifiName, 0xD800) &&
            !values.Type(f12::Setting::WifiName, 0x110000),
        kName, "control characters, surrogates and no code points stay out");
  const std::string wifi_full(prvsly::kWifiPasswordBytesMax, 'x');
  Check(values.SetText(f12::Setting::WifiPassword, wifi_full) &&
            !values.Type(*f12::ControlOf(f12::PanelId::Network, f12::Setting::WifiPassword), U'y'),
        kName, "the Wi-Fi password takes nothing past its 63 bytes");
  const std::string full(f12::kTextMax, 'x');
  Check(values.SetText(f12::Setting::WifiName, full) && !values.Type(f12::Setting::WifiName, U'y') &&
            !values.SetText(f12::Setting::WifiName, full + "y"),
        kName, "and no entry anything past the bytes every entry holds");
  values.SetText(f12::Setting::WifiName, "");
  Check(!values.Erase(f12::Setting::WifiCountry), kName, "and nothing to delete in empty text");
  const f12::Control one_byte{.kind = f12::Kind::Entry, .setting = f12::Setting::WifiCountry, .length_max = 1};
  const f12::Control three_bytes{.kind = f12::Kind::Entry, .setting = f12::Setting::WifiName, .length_max = 3};
  Check(values.Type(one_byte, U'A') && !values.Type(one_byte, U'T') && !values.Type(three_bytes, kWidest) &&
            values.Text(f12::Setting::WifiCountry) == "A",
        kName, "nor past a smaller limit, which takes a character whole or not at all");

  const f12::Control &admin = *f12::ControlOf(f12::PanelId::Administration, f12::Setting::AdminPassword);
  bool each_taken = true;
  for (std::size_t typed = 0; typed < prvsly::admin::kPasswordLongest; ++typed) {
    each_taken = values.Type(admin, kWidest) && each_taken;
  }
  Check(each_taken && values.Text(f12::Setting::AdminPassword).size() == prvsly::admin::kPasswordBytesMax &&
            !values.Type(admin, U'x'),
        kName, "the admin password takes 128 code points of four bytes each and no 129th");
  values.SetText(f12::Setting::AdminPassword, "");
  for (std::size_t typed = 0; typed < prvsly::admin::kPasswordLongest; ++typed) {
    static_cast<void>(values.Type(admin, U'x'));
  }
  Check(values.Text(f12::Setting::AdminPassword).size() == prvsly::admin::kPasswordLongest && !values.Type(admin, U'x'), kName,
        "and 128 of one byte each, its code points counted rather than its bytes");
  const std::string_view held = values.Text(f12::Setting::AdminPassword);
  values.ClearText(f12::Setting::AdminPassword);
  Check(values.Text(f12::Setting::AdminPassword).empty() && std::ranges::all_of(held, [](char byte) { return byte == 0; }), kName,
        "clearing an entry overwrites every byte it held");
}

void TestEmmc() {
  using namespace prvsly::card;
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  constexpr int entry = 5;
  for (auto device : {Device::SdCard, Device::UsbDrive}) {
    mounted_device = device;
    Check(!f12::ShownEntriesOf(values).RowOf(entry), kName, "no allocation on SD or USB");
  }
  mounted_device = Device::EmbeddedMmc;
  values.SetFanChoice(true);
  Check(f12::ShownEntriesOf(values).RowOf(entry) == entry, kName, "Cooling and eMMC-Memory can appear together");
  OpenEntry(input, entry);
  const f12::Target apply{.kind = f12::Target::Kind::Control,
                          .control = f12::ButtonOf(f12::PanelId::Emmc, f12::Action::ApplyEmmc)};
  Check(input.KeyPanel() == f12::PanelId::Emmc && input.Click(apply).kind == f12::Outcome::Kind::None, kName,
        "a full eMMC cannot be allocated");
  values.SetOn(f12::Setting::EmmcMode, true);
  values.SetOn(f12::Setting::EmmcUsed, true);
  input.Click(apply);
  Check(input.Asking() == f12::Action::ApplyEmmc && !input.ActingFocused() &&
            Press(input, PRVSLY_USAGE_RETURN).kind == f12::Outcome::Kind::None, kName, "Create needs explicit consent");
  Press(input, PRVSLY_USAGE_SPACE);
  Check(!input.Asking() && input.KeyPanel() == f12::PanelId::Emmc, kName, "Cancel returns to the preview");
  input.Click(apply);
  Press(input, PRVSLY_USAGE_TAB);
  Check(ActOf(Press(input, PRVSLY_USAGE_SPACE), f12::Action::ApplyEmmc), kName, "explicit Create requests allocation");
  mounted_device.reset();
}

void TestQuestions() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kRestartNext);
  Check(input.Where() == f12::Place::Question && input.Asking() == f12::Action::RestartNext && !input.ActingFocused(), kName,
        "Restart NeXT asks first, Cancel focused");
  Check(Press(input, PRVSLY_USAGE_RETURN).kind == f12::Outcome::Kind::None && input.Where() == f12::Place::Question, kName,
        "Return presses nothing");
  Check(Press(input, PRVSLY_USAGE_SPACE).kind == f12::Outcome::Kind::Moved && input.Where() == f12::Place::Menu, kName,
        "Space on Cancel answers no");
  Press(input, PRVSLY_USAGE_RETURN);
  Press(input, PRVSLY_USAGE_TAB);
  Check(input.ActingFocused() && ActOf(Press(input, PRVSLY_USAGE_SPACE), f12::Action::RestartNext), kName,
        "Tab to Restart and Space restarts");
  OpenEntry(input, kDisplay);
  Check(ActOf(Press(input, PRVSLY_USAGE_POWER), f12::Action::PowerOff) && !input.Asking(), kName,
        "the power key powers off as Power Off does, without asking");
  Press(input, PRVSLY_USAGE_ESCAPE);
  OpenEntry(input, kRestartPreviously);
  Check(input.Where() == f12::Place::Question && input.Asking() == f12::Action::RestartPreviously && !input.ActingFocused(), kName,
        "Restart Previously asks first, Cancel focused, as Restart NeXT does");
  Press(input, PRVSLY_USAGE_ESCAPE);
  OpenEntry(input, kPowerOff);
  Check(input.Where() == f12::Place::Question && input.Asking() == f12::Action::PowerOff && !input.ActingFocused(), kName,
        "Power Off asks first, Cancel focused, as Restart NeXT does");
  Press(input, PRVSLY_USAGE_ESCAPE);
  OpenEntry(input, kAdministration);
  values.SetText(f12::Setting::AdminPassword, kLongEnough);
  values.SetText(f12::Setting::AdminPasswordAgain, kLongEnough);
  const f12::Control *set_password = f12::ButtonOf(f12::PanelId::Administration, f12::Action::SetAdminPassword);
  Check(input.Click({.kind = f12::Target::Kind::Control, .control = set_password}).kind == f12::Outcome::Kind::Moved &&
            input.Asking() == f12::Action::SetAdminPassword && !input.ActingFocused() &&
            Press(input, PRVSLY_USAGE_RETURN).kind == f12::Outcome::Kind::None,
        kName, "Set Password... asks first, Cancel focused and Return doing nothing");
  Check(Press(input, PRVSLY_USAGE_SPACE).kind == f12::Outcome::Kind::Moved && !input.Asking() &&
            input.KeyPanel() == f12::PanelId::Administration,
        kName, "Cancel keeps the old password, back in the Administration panel");
  input.Click({.kind = f12::Target::Kind::Control, .control = set_password});
  Press(input, PRVSLY_USAGE_TAB);
  Check(ActOf(Press(input, PRVSLY_USAGE_SPACE), f12::Action::SetAdminPassword), kName, "only the acting button sets the new password");
}

void TestEject() {
  f12::MenuValues values;
  values.SetDiskInDrive(true);
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kDisks);
  Press(input, PRVSLY_USAGE_TAB);
  Press(input, PRVSLY_USAGE_TAB);
  Press(input, PRVSLY_USAGE_TAB);
  Check(input.Focused()->action == f12::Action::Eject && Press(input, PRVSLY_USAGE_SPACE).kind == f12::Outcome::Kind::Moved &&
            input.Where() == f12::Place::Question && input.Asking() == f12::Action::Eject && !input.ActingFocused(),
        kName, "Eject asks first, as Previous's own dialogs do, Cancel focused");
  Check(Press(input, PRVSLY_USAGE_ESCAPE).kind == f12::Outcome::Kind::Moved && input.Where() == f12::Place::Panel &&
            input.Focused()->action == f12::Action::Eject,
        kName, "Escape answers no, back on Eject");
  const f12::Control *eject = f12::ButtonOf(f12::PanelId::Disks, f12::Action::Eject);
  Check(input.Click({.kind = f12::Target::Kind::Control, .control = eject}).kind == f12::Outcome::Kind::Moved &&
            input.Asking() == f12::Action::Eject,
        kName, "a click on Eject asks too");
  Check(ActOf(input.Click({.kind = f12::Target::Kind::Acting}), f12::Action::Eject) && input.Where() == f12::Place::Panel &&
            input.KeyPanel() == f12::PanelId::Disks,
        kName, "and Eject answered ejects, the Disks panel still open");
}

/**
 * @brief Whether Tab reaches a control of the open panel.
 * @param input The menu's input, a panel open.
 * @param control The control.
 * @return `true` if the control takes the focus on a walk round the panel.
 */
bool TabReaches(f12::MenuInput &input, const f12::Control *control) {
  for (std::size_t step = 0; step < f12::kMaxFocusable; ++step) {
    if (input.Focused() == control) {
      return true;
    }
    Press(input, PRVSLY_USAGE_TAB);
  }
  return false;
}

void TestDisabledButtons() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kDisks);
  const f12::Control *eject = f12::ButtonOf(f12::PanelId::Disks, f12::Action::Eject);
  const f12::Control *blank = f12::ButtonOf(f12::PanelId::Disks, f12::Action::NewBlankDisk);
  const f12::Control *insert = f12::ButtonOf(f12::PanelId::Disks, f12::Action::InsertDisk);
  Check(!f12::IsEnabled(*eject, values) && f12::IsEnabled(*blank, values) && f12::IsEnabled(*insert, values), kName,
        "a SCSI target with no disk in it leaves Eject disabled and the other two buttons enabled");
  Check(!TabReaches(input, eject) && TabReaches(input, blank) && TabReaches(input, insert), kName,
        "Tab passes the disabled Eject and reaches the other two");
  Check(input.Click({.kind = f12::Target::Kind::Control, .control = eject}).kind == f12::Outcome::Kind::None &&
            input.Where() == f12::Place::Panel && !input.Asking(),
        kName, "a click on the disabled Eject does nothing, and asks nothing");
  values.SetDiskInDrive(true);
  Check(f12::IsEnabled(*eject, values) && TabReaches(input, eject), kName, "a disk in the drive enables Eject and Tab reaches it");
  values.SetChoice(f12::Setting::Drive, kOpticalDrive);
  Check(!f12::IsEnabled(*blank, values) && !TabReaches(input, blank) && TabReaches(input, insert), kName,
        "an optical drive leaves New Blank Disk... disabled for Tab, and Insert Disk... enabled");
  Check(input.Click({.kind = f12::Target::Kind::Control, .control = blank}).kind == f12::Outcome::Kind::None &&
            input.Where() == f12::Place::Panel && !input.Choosing(),
        kName, "and a click on it opens nothing");
  Check(f12::IsEnabled(*f12::ControlOf(f12::PanelId::Disks, f12::Setting::Drive), values), kName, "a control that names no condition is always enabled");
}

/** @brief Set Password... stays disabled while either entry is too short, and
 *         shows an alert with OK alone in place of its question where the two
 *         differ, which any answer closes, back on New Password (#819). */
void TestAdminPasswordRefusals() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kAdministration);
  const f12::Control *set_password = f12::ButtonOf(f12::PanelId::Administration, f12::Action::SetAdminPassword);
  const f12::Target click{.kind = f12::Target::Kind::Control, .control = set_password};
  values.SetText(f12::Setting::AdminPassword, kTooShort);
  values.SetText(f12::Setting::AdminPasswordAgain, kTooShort);
  Check(!f12::IsEnabled(*set_password, values) && !TabReaches(input, set_password), kName,
        "seven characters in both entries leave Set Password... disabled, which Tab passes");
  Check(input.Click(click).kind == f12::Outcome::Kind::None && !input.Asking(), kName, "and a click on it asks nothing");
  values.SetText(f12::Setting::AdminPasswordAgain, kLongEnough);
  Check(!f12::IsEnabled(*set_password, values), kName, "one entry too short still leaves it disabled");
  values.SetText(f12::Setting::AdminPassword, kLongEnough);
  values.SetText(f12::Setting::AdminPasswordAgain, kOtherLongEnough);
  Check(f12::IsEnabled(*set_password, values) && input.Click(click).kind == f12::Outcome::Kind::Moved &&
            input.Where() == f12::Place::Question && input.Asking() == f12::Action::AdminPasswordsDiffer && input.ActingFocused(),
        kName, "two long enough entries that differ show the alert in place of the question, its OK focused");
  Check(Press(input, PRVSLY_USAGE_TAB).kind == f12::Outcome::Kind::None && input.ActingFocused(), kName,
        "Tab has no other button to go to");
  Check(Press(input, PRVSLY_USAGE_RETURN).kind == f12::Outcome::Kind::Moved && !input.Asking() && input.Where() == f12::Place::Panel &&
            input.Focused()->setting == f12::Setting::AdminPassword && values.Text(f12::Setting::AdminPassword) == kLongEnough,
        kName, "Return closes it, back on New Password, both entries as they were");
  input.Click(click);
  Check(Press(input, PRVSLY_USAGE_SPACE).kind == f12::Outcome::Kind::Moved && !input.Asking() &&
            input.Focused()->setting == f12::Setting::AdminPassword,
        kName, "Space closes it the same way");
  input.Click(click);
  Check(Press(input, PRVSLY_USAGE_ESCAPE).kind == f12::Outcome::Kind::Moved && !input.Asking() &&
            input.Focused()->setting == f12::Setting::AdminPassword,
        kName, "and so does Escape");
  input.Click(click);
  Check(input.Click({.kind = f12::Target::Kind::Acting}).kind == f12::Outcome::Kind::Moved && !input.Asking() &&
            input.Focused()->setting == f12::Setting::AdminPassword,
        kName, "a click on OK closes it and sets nothing");
  values.SetText(f12::Setting::AdminPasswordAgain, kLongEnough);
  Check(input.Click(click).kind == f12::Outcome::Kind::Moved && input.Asking() == f12::Action::SetAdminPassword && !input.ActingFocused(),
        kName, "two equal entries ask the question, Cancel focused");
}

/**
 * @brief A click on a control of a panel.
 * @param panel The panel.
 * @param setting The value the control shows.
 * @param option What the click picks, or `-1` for nothing.
 * @return The click's target.
 */
f12::Target On(f12::PanelId panel, f12::Setting setting, int option) {
  return {.kind = f12::Target::Kind::Control, .control = f12::ControlOf(panel, setting), .option = option};
}

void TestClicks() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  Check(input.Click({.kind = f12::Target::Kind::Entry, .entry = kStartup}).kind == f12::Outcome::Kind::Moved &&
            input.KeyPanel() == f12::PanelId::Startup && input.Lit() == kStartup && input.Where() == f12::Place::Panel,
        kName, "a click on an entry lights it and opens its panel");
  Check(ChangedOf(input.Click(On(f12::PanelId::Startup, f12::Setting::StartFrom, 2)), f12::Setting::StartFrom) &&
            values.Choice(f12::Setting::StartFrom) == 2 && input.Focused()->setting == f12::Setting::StartFrom,
        kName, "a click on a radio button chooses it and focuses its group");
  Check(input.Click(On(f12::PanelId::Startup, f12::Setting::StartFrom, 2)).kind == f12::Outcome::Kind::Moved, kName,
        "and a second click on it changes nothing");
  Check(ChangedOf(input.Click(On(f12::PanelId::Startup, f12::Setting::Verbose, -1)), f12::Setting::Verbose) &&
            values.On(f12::Setting::Verbose) && input.Focused()->setting == f12::Setting::Verbose,
        kName, "a click on a switch turns it over and focuses it");
  Check(input.Click(On(f12::PanelId::Machine, f12::Setting::Model, 1)).kind == f12::Outcome::Kind::None, kName,
        "a control of a panel that isn't open takes no click");

  input.Click({.kind = f12::Target::Kind::Entry, .entry = kNetwork});
  Check(input.Click(On(f12::PanelId::Network, f12::Setting::WifiNetwork, 0)).kind == f12::Outcome::Kind::Moved &&
            input.Focused()->setting == f12::Setting::WifiNetwork,
        kName, "a click in a list of no networks only focuses it");
  Check(ActOf(input.Click({.kind = f12::Target::Kind::Control, .control = f12::ButtonOf(f12::PanelId::Network, f12::Action::ScanWifi)}),
              f12::Action::ScanWifi),
        kName, "a click on a button presses it");
  values.SetRows(f12::Setting::WifiNetwork, 2);
  Check(ChangedOf(input.Click(On(f12::PanelId::Network, f12::Setting::WifiNetwork, 0)), f12::Setting::WifiNetwork) &&
            values.Choice(f12::Setting::WifiNetwork) == 0,
        kName, "a click on a list's chosen row takes it again");

  input.Click({.kind = f12::Target::Kind::Entry, .entry = kRestartNext});
  Check(input.Where() == f12::Place::Question && input.Click({.kind = f12::Target::Kind::Entry, .entry = 0}).kind == f12::Outcome::Kind::None &&
            input.Where() == f12::Place::Question,
        kName, "a question takes no click but on its buttons");
  Check(input.Click({.kind = f12::Target::Kind::Cancel}).kind == f12::Outcome::Kind::Moved && input.Where() == f12::Place::Panel, kName,
        "a click on Cancel answers no, back in the panel");
  input.Click({.kind = f12::Target::Kind::Entry, .entry = kRestartNext});
  Check(ActOf(input.Click({.kind = f12::Target::Kind::Acting}), f12::Action::RestartNext), kName, "and one on Restart restarts");
}

/**
 * @brief A click on a panel's title bar, its close button or into it.
 * @param kind `Target::Kind::TitleBar`, `Target::Kind::Close` or
 *        `Target::Kind::Window`.
 * @param panel The panel.
 * @return The click's target.
 */
f12::Target OnPanel(f12::Target::Kind kind, f12::PanelId panel) { return {.kind = kind, .panel = panel}; }

/** @brief Several panels open at once, the front one the key window, whose entry the menu selects. */
void TestKeyWindow() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kStartup);
  Press(input, PRVSLY_USAGE_TAB);
  const f12::Control *startup_focus = input.Focused();
  Check(input.Click({.kind = f12::Target::Kind::Entry, .entry = kNetwork}).kind == f12::Outcome::Kind::Moved &&
            input.KeyPanel() == f12::PanelId::Network && input.Lit() == kNetwork && input.Windows().IsOpen(f12::PanelId::Startup) &&
            input.Focused()->setting == f12::Setting::Connection,
        kName, "a click on another entry opens its panel in front as the key window, the first open behind it, and the menu selects it");
  Check(input.Click(OnPanel(f12::Target::Kind::Window, f12::PanelId::Startup)).kind == f12::Outcome::Kind::Moved &&
            input.KeyPanel() == f12::PanelId::Startup && input.Lit() == kStartup && input.Focused() == startup_focus,
        kName, "a click into the panel behind brings it to the front as the key window, its focus where it was");
  Check(input.Click(OnPanel(f12::Target::Kind::Window, f12::PanelId::Startup)).kind == f12::Outcome::Kind::None, kName,
        "a click into the key window brings nothing to the front");
  Check(input.Click({.kind = f12::Target::Kind::Entry, .entry = kNetwork}).kind == f12::Outcome::Kind::Moved &&
            input.KeyPanel() == f12::PanelId::Network && input.Lit() == kNetwork,
        kName, "an open panel's entry brings it to the front as the key window");
  Check(input.Click(OnPanel(f12::Target::Kind::TitleBar, f12::PanelId::Startup)).kind == f12::Outcome::Kind::Moved &&
            input.KeyPanel() == f12::PanelId::Startup && input.Lit() == kStartup,
        kName, "and so does a press on the title bar of a panel behind");
  Check(input.Click(OnPanel(f12::Target::Kind::TitleBar, f12::PanelId::Startup)).kind == f12::Outcome::Kind::None, kName,
        "one on the key window's title bar changes nothing");
  Check(input.Click(OnPanel(f12::Target::Kind::Close, f12::PanelId::Network)).kind == f12::Outcome::Kind::Moved &&
            !input.Windows().IsOpen(f12::PanelId::Network) && input.KeyPanel() == f12::PanelId::Startup && input.Lit() == kStartup,
        kName, "the close button of a panel behind closes it, the key window staying");
  Check(input.Click(OnPanel(f12::Target::Kind::Close, f12::PanelId::Network)).kind == f12::Outcome::Kind::None, kName,
        "and closes nothing once it is closed");
  input.Click({.kind = f12::Target::Kind::Entry, .entry = kDisplay});
  input.Click({.kind = f12::Target::Kind::Entry, .entry = kNetwork});
  Check(Press(input, PRVSLY_USAGE_ESCAPE).kind == f12::Outcome::Kind::Moved && input.Where() == f12::Place::Panel &&
            input.KeyPanel() == f12::PanelId::Display && input.Lit() == kDisplay,
        kName, "Escape closes the key window, and the next one in front becomes the key window with its entry selected");
  Check(input.Click(OnPanel(f12::Target::Kind::Close, f12::PanelId::Display)).kind == f12::Outcome::Kind::Moved &&
            input.KeyPanel() == f12::PanelId::Startup && input.Lit() == kStartup && input.Where() == f12::Place::Panel,
        kName, "so does the key window's close button");
  input.Click({.kind = f12::Target::Kind::Entry, .entry = kRestartNext});
  Check(input.Where() == f12::Place::Question && input.Lit() == kRestartNext, kName, "an entry's question over the panels selects its entry");
  Check(Press(input, PRVSLY_USAGE_ESCAPE).kind == f12::Outcome::Kind::Moved && input.Where() == f12::Place::Panel && input.Lit() == kStartup,
        kName, "and Escape, its safe answer, gives the selection back to the key window");
  input.Click({.kind = f12::Target::Kind::Entry, .entry = kDisks});
  Press(input, PRVSLY_USAGE_F12);
  input.Open();
  Check(input.Where() == f12::Place::Panel && input.KeyPanel() == f12::PanelId::Disks && input.Lit() == kDisks &&
            input.Windows().FrontToBack().size() == 2,
        kName, "the menu opens again with its panels as they were, the key window's entry selected");
  Press(input, PRVSLY_USAGE_ESCAPE);
  Check(Press(input, PRVSLY_USAGE_ESCAPE).kind == f12::Outcome::Kind::Moved && input.Where() == f12::Place::Menu && !input.KeyPanel() &&
            input.Lit() == kStartup,
        kName, "with the last panel closed the menu has the keys, the closed panel's entry lit");
  Check(Press(input, PRVSLY_USAGE_ESCAPE).kind == f12::Outcome::Kind::Leave, kName, "and Escape leaves it");
  input.Open();
  input.Click({.kind = f12::Target::Kind::Entry, .entry = kMachine});
  input.Click({.kind = f12::Target::Kind::Entry, .entry = kStartup});
  input.Show(f12::PanelId::Machine);
  Check(input.KeyPanel() == f12::PanelId::Machine && input.Windows().IsOpen(f12::PanelId::Startup), kName,
        "a panel opened for a message comes to the front, the others open behind it");
}

/** @brief F10 takes the keyboard from the key window to the menu and back, so the keyboard alone opens a second panel. */
void TestMenuFocusKey() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  Check(Press(input, PRVSLY_USAGE_F10).kind == f12::Outcome::Kind::None && input.Where() == f12::Place::Menu &&
            input.Lit() == f12::kNoEntry,
        kName, "with no panel open F10 does nothing");
  OpenEntry(input, kStartup);
  Press(input, PRVSLY_USAGE_TAB);
  const f12::Control *startup_focus = input.Focused();
  Check(Press(input, PRVSLY_USAGE_F10).kind == f12::Outcome::Kind::Moved && input.Where() == f12::Place::Menu &&
            input.Lit() == kStartup && input.KeyPanel() == f12::PanelId::Startup && input.Focused() == nullptr,
        kName, "F10 in a panel gives the keys to the menu, the key window's entry lit and the panel still open");
  Check(Press(input, PRVSLY_USAGE_F10).kind == f12::Outcome::Kind::Moved && input.Where() == f12::Place::Panel &&
            input.KeyPanel() == f12::PanelId::Startup && input.Lit() == kStartup && input.Focused() == startup_focus,
        kName, "F10 in the menu gives them back to the key window, at the control it had");
  Press(input, PRVSLY_USAGE_F10);
  for (int step = 0; step < 5; ++step) {
    Press(input, PRVSLY_USAGE_UP);
  }
  Check(input.Lit() == kDisplay && Press(input, PRVSLY_USAGE_RETURN).kind == f12::Outcome::Kind::Moved &&
            input.Where() == f12::Place::Panel && input.KeyPanel() == f12::PanelId::Display && input.Lit() == kDisplay &&
            input.Windows().FrontToBack().size() == 2,
        kName, "in the menu the arrows and Return open a second panel in front as the key window, by the keyboard alone");
  Press(input, PRVSLY_USAGE_F10);
  for (int step = 0; step < 5; ++step) {
    Press(input, PRVSLY_USAGE_DOWN);
  }
  Check(Press(input, PRVSLY_USAGE_RIGHT).kind == f12::Outcome::Kind::Moved && input.Where() == f12::Place::Panel &&
            input.KeyPanel() == f12::PanelId::Startup && input.Focused() == startup_focus && input.Windows().FrontToBack().size() == 2,
        kName, "and Right brings an open panel to the front as the key window, its focus where it was");
  Press(input, PRVSLY_USAGE_F10);
  Check(Press(input, PRVSLY_USAGE_SPACE).kind == f12::Outcome::Kind::Moved && input.Where() == f12::Place::Panel &&
            input.KeyPanel() == f12::PanelId::Startup && input.Focused() == startup_focus,
        kName, "Space on the key window's own entry gives the keys back to it");
  Press(input, PRVSLY_USAGE_F10);
  Check(Press(input, PRVSLY_USAGE_ESCAPE).kind == f12::Outcome::Kind::Leave && input.Windows().FrontToBack().size() == 2, kName,
        "Escape in the menu still closes the menu, the panels open");
  input.Open();
  Check(input.Where() == f12::Place::Panel && input.KeyPanel() == f12::PanelId::Startup, kName,
        "which opens again with the keys in the key window");
  Check(Press(input, PRVSLY_USAGE_ESCAPE).kind == f12::Outcome::Kind::Moved && input.Where() == f12::Place::Panel &&
            input.KeyPanel() == f12::PanelId::Display && !input.Windows().IsOpen(f12::PanelId::Startup),
        kName, "Escape in a panel still closes the key window");
  Press(input, PRVSLY_USAGE_F10);
  Press(input, PRVSLY_USAGE_DOWN);
  Press(input, PRVSLY_USAGE_DOWN);
  Check(Press(input, PRVSLY_USAGE_F10).kind == f12::Outcome::Kind::Moved && input.Where() == f12::Place::Panel &&
            input.KeyPanel() == f12::PanelId::Display && input.Lit() == kDisplay,
        kName, "F10 from another entry lit gives the keys back to the key window, its entry lit again");
  Press(input, PRVSLY_USAGE_F10);
  Check(input.Click(OnPanel(f12::Target::Kind::TitleBar, f12::PanelId::Display)).kind == f12::Outcome::Kind::Moved &&
            input.Where() == f12::Place::Panel && input.KeyPanel() == f12::PanelId::Display,
        kName, "a click on the key window's title bar from the menu gives it the keys");
  Press(input, PRVSLY_USAGE_F10);
  OpenEntry(input, kRestartNext);
  Check(Press(input, PRVSLY_USAGE_F10).kind == f12::Outcome::Kind::None && input.Where() == f12::Place::Question, kName,
        "a question takes no F10");
  Check(Press(input, PRVSLY_USAGE_ESCAPE).kind == f12::Outcome::Kind::Moved && input.Where() == f12::Place::Panel &&
            input.KeyPanel() == f12::PanelId::Display && input.Lit() == kDisplay,
        kName, "and its Escape gives the keys to the key window");
}

void TestStartDiskProtection() {
  f12::MenuValues values;
  values.SetChoice(f12::Setting::StartFrom, kStartsFromScsiDisk);
  values.SetChoice(f12::Setting::Drive, kStartTarget);
  values.SetChoice(f12::Setting::DriveKind, kHardDiskKind);
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kDisks);
  const f12::Control *protect = f12::ControlOf(f12::PanelId::Disks, f12::Setting::WriteProtected);
  const f12::Target click = On(f12::PanelId::Disks, f12::Setting::WriteProtected, -1);
  Check(protect != nullptr && !f12::IsEnabled(*protect, values) && !TabReaches(input, protect), kName,
        "the hard disk the NeXT starts from leaves Write Protected disabled, and Tab passes it");
  Check(input.Click(click).kind == f12::Outcome::Kind::None && !values.On(f12::Setting::WriteProtected), kName,
        "and a click on it leaves the disk unprotected");
  values.SetChoice(f12::Setting::DriveKind, kCdRomKind);
  Check(f12::IsEnabled(*protect, values) && TabReaches(input, protect), kName, "a CD-ROM drive in that target can be protected");
  values.SetChoice(f12::Setting::DriveKind, kHardDiskKind);
  values.SetChoice(f12::Setting::Drive, kOtherTarget);
  Check(f12::IsEnabled(*protect, values), kName, "so can a hard disk in another target");
  values.SetChoice(f12::Setting::Drive, kStartTarget);
  values.SetChoice(f12::Setting::StartFrom, kStartsFromRomMonitor);
  Check(f12::IsEnabled(*protect, values), kName, "and the first target's hard disk where the NeXT starts from its ROM monitor");
  values.SetChoice(f12::Setting::StartFrom, kStartsFromScsiDisk);
  values.SetOn(f12::Setting::WriteProtected, true);
  Check(f12::IsEnabled(*protect, values) && ChangedOf(input.Click(click), f12::Setting::WriteProtected) &&
            !values.On(f12::Setting::WriteProtected) && !f12::IsEnabled(*protect, values),
        kName, "a start disk already protected takes the click that unprotects it, and then no other");
}

/**
 * @brief The path of the image chosen.
 * @param input The menu's input.
 * @return It; `"(none)"` for no image.
 */
std::string ChosenPath(const f12::MenuInput &input) {
  std::array<char, prvsly::next::kCardPathBytes> path{};
  return input.Browser().ImagePath(path) ? std::string{path.data()} : std::string{"(none)"};
}

void TestChooserKeys() {
  f12::MenuValues values;
  f12::MenuInput input(values, {.folders = f12::testing::ReadCard});
  input.SetBrowserRows(8);
  input.Open();
  OpenEntry(input, kDisks);
  while (input.Focused()->action != f12::Action::InsertDisk) {
    Press(input, PRVSLY_USAGE_TAB);
  }
  Check(Press(input, PRVSLY_USAGE_SPACE).kind == f12::Outcome::Kind::Moved && input.Where() == f12::Place::Chooser &&
            input.Choosing() == f12::Action::InsertDisk && input.ChooserAt() == f12::ChooserFocus::Choices,
        kName, "Insert Disk... opens its panel, the keyboard at the browser");
  Check(input.Browser().Columns() == 2 && input.Browser().Title(1) == "disks" && !input.Browser().ImageChosen(), kName,
        "on the disks folder, with nothing chosen");
  Check(Press(input, PRVSLY_USAGE_RETURN).kind == f12::Outcome::Kind::None && input.Where() == f12::Place::Chooser, kName,
        "Return presses nothing while no image is chosen");
  Check(Press(input, PRVSLY_USAGE_DOWN).kind == f12::Outcome::Kind::Moved && input.Browser().Columns() == 3 &&
            Press(input, PRVSLY_USAGE_RETURN).kind == f12::Outcome::Kind::None,
        kName, "down chooses a folder, which opens beside, and Return still presses nothing");
  Check(Press(input, PRVSLY_USAGE_RIGHT).kind == f12::Outcome::Kind::Moved && ChosenPath(input) == "disks/nextstep/nextstep-3.0.img", kName,
        "right goes into the folder and chooses its image");
  Check(Press(input, PRVSLY_USAGE_LEFT).kind == f12::Outcome::Kind::Moved && ChosenPath(input) == "(none)" &&
            Press(input, PRVSLY_USAGE_LEFT).kind == f12::Outcome::Kind::Moved && Press(input, PRVSLY_USAGE_LEFT).kind == f12::Outcome::Kind::None,
        kName, "left goes back up to the root, and no further");
  Check(Press(input, PRVSLY_USAGE_RIGHT).kind == f12::Outcome::Kind::Moved && Press(input, PRVSLY_USAGE_DOWN).kind == f12::Outcome::Kind::Moved &&
            ChosenPath(input) == "disks/blank.sd",
        kName, "and right again, down to an image");
  Check(ActOf(Press(input, PRVSLY_USAGE_RETURN), f12::Action::InsertDisk) && input.Where() == f12::Place::Panel && !input.Choosing() &&
            ChosenPath(input) == "disks/blank.sd",
        kName, "Return presses Insert while an image is chosen, the panel closes and the image stays to be asked for");
  f12::testing::OpenChooser(input, f12::Action::InsertDisk);
  Check(input.Browser().Columns() == 2 && input.Browser().Title(1) == "disks", kName, "it opens on the folder Insert last used");
  static_cast<void>(input.Click({.kind = f12::Target::Kind::ChoiceRow, .option = 0, .column = 1}));
  static_cast<void>(Press(input, PRVSLY_USAGE_RIGHT));
  static_cast<void>(Press(input, PRVSLY_USAGE_RETURN));
  f12::testing::OpenChooser(input, f12::Action::InsertDisk);
  Check(input.Browser().Columns() == 3 && input.Browser().Title(2) == "nextstep", kName, "and on a folder below it once that was where it was used");
}

void TestChooserButtons() {
  f12::MenuValues values;
  f12::MenuInput input(values, {.folders = f12::testing::ReadCard});
  f12::testing::OpenChooser(input, f12::Action::InsertDisk);
  Check(Press(input, PRVSLY_USAGE_TAB).kind == f12::Outcome::Kind::Moved && input.ChooserAt() == f12::ChooserFocus::Cancel &&
            Press(input, PRVSLY_USAGE_TAB).kind == f12::Outcome::Kind::Moved && input.ChooserAt() == f12::ChooserFocus::Choices,
        kName, "Tab walks the browser and Cancel, and leaves out Insert while no image is chosen");
  static_cast<void>(Press(input, PRVSLY_USAGE_DOWN));
  static_cast<void>(Press(input, PRVSLY_USAGE_DOWN));
  Press(input, PRVSLY_USAGE_TAB);
  Press(input, PRVSLY_USAGE_TAB);
  Check(input.ChooserAt() == f12::ChooserFocus::Acting, kName, "with an image chosen Tab reaches Insert too");
  input.Key({.usage = PRVSLY_USAGE_TAB, .modifiers = PRVSLY_MODIFIER_LEFT_SHIFT});
  Check(input.ChooserAt() == f12::ChooserFocus::Cancel && Press(input, PRVSLY_USAGE_RIGHT).kind == f12::Outcome::Kind::Moved &&
            input.ChooserAt() == f12::ChooserFocus::Acting,
        kName, "Shift-Tab walks back, and an arrow moves between the buttons");
  Check(ActOf(Press(input, PRVSLY_USAGE_SPACE), f12::Action::InsertDisk) && input.Where() == f12::Place::Panel, kName,
        "Space on Insert inserts");
  f12::testing::OpenChooser(input, f12::Action::InsertDisk);
  Press(input, PRVSLY_USAGE_TAB);
  Check(Press(input, PRVSLY_USAGE_SPACE).kind == f12::Outcome::Kind::Moved && input.Where() == f12::Place::Panel && !input.Choosing(), kName,
        "Space on Cancel closes it without inserting");
  f12::testing::OpenChooser(input, f12::Action::InsertDisk);
  Check(Press(input, PRVSLY_USAGE_ESCAPE).kind == f12::Outcome::Kind::Moved && input.Where() == f12::Place::Panel, kName, "Escape cancels");
  f12::testing::OpenChooser(input, f12::Action::InsertDisk);
  Check(Press(input, PRVSLY_USAGE_F12).kind == f12::Outcome::Kind::Leave, kName, "F12 leaves the menu");
  input.Open();
  Check(!input.Choosing() && input.Where() == f12::Place::Panel && input.KeyPanel() == f12::PanelId::Disks, kName,
        "and the menu opens again on the Disks panel, without the chooser");
}

void TestChooserClicks() {
  f12::MenuValues values;
  f12::MenuInput input(values, {.folders = f12::testing::ReadCard});
  input.SetBrowserRows(1);
  Check(f12::testing::OpenChooser(input, f12::Action::InsertDisk).kind == f12::Outcome::Kind::Moved && input.Where() == f12::Place::Chooser, kName,
        "a click on Insert Disk... opens its panel");
  Check(input.Click({.kind = f12::Target::Kind::ChoiceRow, .option = 0, .column = 1}).kind == f12::Outcome::Kind::Moved &&
            input.Browser().Columns() == 3 && input.Click({.kind = f12::Target::Kind::Acting}).kind == f12::Outcome::Kind::None,
        kName, "a click on a folder chooses it, and Insert takes no click while a folder is chosen");
  Check(input.Click({.kind = f12::Target::Kind::ChoiceRow, .option = 2, .column = 1}).kind == f12::Outcome::Kind::Moved &&
            ChosenPath(input) == "disks/nextstep-3.3.img" && input.Browser().Top(1) == 2,
        kName, "a click on an image chooses it, its row scrolled into sight");
  Check(input.Click({.kind = f12::Target::Kind::ChoiceRow, .option = 9, .column = 1}).kind == f12::Outcome::Kind::None, kName,
        "a click on a row that is not there does nothing");
  Check(input.Click({.kind = f12::Target::Kind::ChoiceArrow, .option = -1, .column = 1}).kind == f12::Outcome::Kind::Moved &&
            input.Browser().Top(1) == 1 && input.Click({.kind = f12::Target::Kind::ChoiceArrow, .option = 1, .column = 1}).kind == f12::Outcome::Kind::Moved &&
            input.Click({.kind = f12::Target::Kind::ChoiceArrow, .option = 1, .column = 1}).kind == f12::Outcome::Kind::None,
        kName, "a column's arrows scroll it, to its end");
  Check(input.Click({.kind = f12::Target::Kind::StripArrow, .option = -1}).kind == f12::Outcome::Kind::None, kName,
        "the strip's arrow does nothing while every column shows");
  Check(ActOf(input.Click({.kind = f12::Target::Kind::Acting}), f12::Action::InsertDisk) && input.Where() == f12::Place::Panel, kName,
        "a click on Insert inserts");
  f12::testing::OpenChooser(input, f12::Action::InsertDisk);
  Check(input.Click({.kind = f12::Target::Kind::Entry, .entry = 0}).kind == f12::Outcome::Kind::None && input.Where() == f12::Place::Chooser &&
            input.Click({.kind = f12::Target::Kind::Cancel}).kind == f12::Outcome::Kind::Moved && input.Where() == f12::Place::Panel,
        kName, "the panel takes no click but its own, and Cancel closes it");
}

/// The size New Blank Disk... has chosen when it opens for a SCSI target: the sixth of the hard disks, 660 MB.
constexpr std::size_t kHardDiskDefault = 5;
/// The rows of the list of sizes the tests show at once.
constexpr std::size_t kSizesInView = 3;

/**
 * @brief The drive row of the Disks panel that takes a kind of blank disk.
 * @param kind The kind: none for a drive that comes formatted.
 * @return The row, from `0`; the first that has this kind.
 */
int DriveTaking(std::optional<prvsly::next::BlankKind> kind) {
  int row = 0;
  while (prvsly::next::BlankKindFor(static_cast<std::size_t>(row)) != kind) {
    ++row;
  }
  return row;
}

void TestNewBlankDisk() {
  f12::MenuValues values;
  f12::MenuInput input(values, {.folders = f12::testing::ReadCard});
  input.SetSizeRows(kSizesInView);
  Check(f12::testing::OpenChooser(input, f12::Action::NewBlankDisk).kind == f12::Outcome::Kind::Moved && input.Where() == f12::Place::Chooser &&
            input.Choosing() == f12::Action::NewBlankDisk && input.ChooserAt() == f12::ChooserFocus::Choices,
        kName, "New Blank Disk... opens its panel, the keyboard at the list of sizes");
  Check(input.Sizes().Chosen() == kHardDiskDefault && input.ChosenBlank() != nullptr && input.ChosenBlank()->file == "blank660.sd" &&
            input.Sizes().Top() + kSizesInView > kHardDiskDefault,
        kName, "a SCSI target's list has the 660 MB disk chosen and in sight");
  Check(Press(input, PRVSLY_USAGE_DOWN).kind == f12::Outcome::Kind::Moved && input.ChosenBlank()->file == "blank660x.sd" &&
            Press(input, PRVSLY_USAGE_UP).kind == f12::Outcome::Kind::Moved && Press(input, PRVSLY_USAGE_UP).kind == f12::Outcome::Kind::Moved &&
            input.ChosenBlank()->file == "blank400.sd",
        kName, "up and down choose the size before and after");
  Check(Press(input, PRVSLY_USAGE_LEFT).kind == f12::Outcome::Kind::None && Press(input, PRVSLY_USAGE_RIGHT).kind == f12::Outcome::Kind::None, kName,
        "left and right move nowhere in a list of one column");
  Check(Press(input, PRVSLY_USAGE_TAB).kind == f12::Outcome::Kind::Moved && input.ChooserAt() == f12::ChooserFocus::Cancel &&
            Press(input, PRVSLY_USAGE_TAB).kind == f12::Outcome::Kind::Moved && input.ChooserAt() == f12::ChooserFocus::Acting,
        kName, "Tab reaches Cancel and Create, which a size always lets act");
  Check(ActOf(Press(input, PRVSLY_USAGE_SPACE), f12::Action::NewBlankDisk) && input.Where() == f12::Place::Panel && !input.Choosing() &&
            input.ChosenBlank()->file == "blank400.sd",
        kName, "Space on it acts, the panel closes and the size stays to be asked for");
  f12::testing::OpenChooser(input, f12::Action::NewBlankDisk);
  Check(input.Sizes().Chosen() == kHardDiskDefault, kName, "and it opens on the default again");
  Check(ActOf(Press(input, PRVSLY_USAGE_RETURN), f12::Action::NewBlankDisk), kName, "Return acts from the list");
  f12::testing::OpenChooser(input, f12::Action::NewBlankDisk);
  Check(Press(input, PRVSLY_USAGE_ESCAPE).kind == f12::Outcome::Kind::Moved && input.Where() == f12::Place::Panel && !input.Choosing(), kName,
        "Escape cancels");
}

void TestNewBlankDiskClicks() {
  f12::MenuValues values;
  f12::MenuInput input(values, {.folders = f12::testing::ReadCard});
  input.SetSizeRows(kSizesInView);
  f12::testing::OpenChooser(input, f12::Action::NewBlankDisk);
  Check(input.Click({.kind = f12::Target::Kind::ChoiceRow, .option = 1, .column = 0}).kind == f12::Outcome::Kind::Moved &&
            input.ChosenBlank()->file == "blank250.sd" && input.Sizes().Top() <= 1,
        kName, "a click on a size chooses it, its row scrolled into sight");
  Check(input.Click({.kind = f12::Target::Kind::ChoiceRow, .option = 99, .column = 0}).kind == f12::Outcome::Kind::None &&
            input.ChosenBlank()->file == "blank250.sd",
        kName, "a click on a row that is not there does nothing");
  Check(input.Click({.kind = f12::Target::Kind::ChoiceArrow, .option = 1, .column = 0}).kind == f12::Outcome::Kind::Moved &&
            input.Click({.kind = f12::Target::Kind::ChoiceArrow, .option = -1, .column = 0}).kind == f12::Outcome::Kind::Moved,
        kName, "the list's arrows scroll it");
  Check(ActOf(input.Click({.kind = f12::Target::Kind::Acting}), f12::Action::NewBlankDisk) && input.Where() == f12::Place::Panel, kName,
        "a click on Create acts");
  f12::testing::OpenChooser(input, f12::Action::NewBlankDisk);
  Check(input.Click({.kind = f12::Target::Kind::Cancel}).kind == f12::Outcome::Kind::Moved && input.Where() == f12::Place::Panel, kName,
        "and one on Cancel closes it");
}

void TestNewBlankDiskDrives() {
  f12::MenuValues values;
  f12::MenuInput input(values, {.folders = f12::testing::ReadCard});
  values.SetChoice(f12::Setting::Drive, DriveTaking(prvsly::next::BlankKind::Floppy));
  f12::testing::OpenChooser(input, f12::Action::NewBlankDisk);
  Check(input.Where() == f12::Place::Chooser && input.ChosenBlank() != nullptr && input.ChosenBlank()->file == "blank1440.fd", kName,
        "the floppy drive's list has the 1.44 MB floppy chosen");
  static_cast<void>(Press(input, PRVSLY_USAGE_ESCAPE));
  values.SetChoice(f12::Setting::Drive, DriveTaking(std::nullopt));
  Check(f12::testing::OpenChooser(input, f12::Action::NewBlankDisk).kind == f12::Outcome::Kind::None && input.Where() == f12::Place::Panel &&
            !input.Choosing(),
        kName, "an optical drive has no blank disk, and the button opens nothing");
}

/// The rows Choose ROM...'s list shows at once in the test.
constexpr std::size_t kRomsInView = 3;
/// The Turbos' ROM's row in `f12::testing::ReadRoms` for a 68040 machine.
constexpr std::size_t kTurboRomRow = 1;
/// The NeXTstation Turbo Color's place in `next::kMachines`.
constexpr int kStationTurboColor = 6;

void TestChooseRom() {
  f12::MenuValues values;
  values.SetChoice(f12::Setting::Machine, kStationTurboColor);
  f12::MenuInput input(values, {.folders = f12::testing::ReadCard, .roms = f12::testing::ReadRoms});
  input.SetRomRows(kRomsInView);
  input.SetRomInUse("Rev_3.3_v74.BIN");
  Check(f12::testing::OpenChooser(input, f12::Action::ChooseRom, f12::PanelId::Machine).kind == f12::Outcome::Kind::Moved &&
            input.Where() == f12::Place::Chooser && input.Choosing() == f12::Action::ChooseRom &&
            input.ChooserAt() == f12::ChooserFocus::Choices,
        kName, "Choose ROM... opens its panel, the keyboard at the list of the card's ROMs");
  Check(input.ListNames().size() == 2 && input.ListNotes()[1] == "Turbos and Color" && input.ListChoice().Chosen() == kTurboRomRow &&
            input.ChosenRom() == "Rev_3.3_v74.BIN" && input.CanAct(),
        kName, "each ROM that starts the machine chosen with the machines it starts, the one in use chosen");
  Check(Press(input, PRVSLY_USAGE_UP).kind == f12::Outcome::Kind::Moved && input.ChosenRom() == "Rev_2.5_v66.BIN" &&
            ActOf(Press(input, PRVSLY_USAGE_RETURN), f12::Action::ChooseRom) && input.Where() == f12::Place::Panel &&
            input.ChosenRom() == "Rev_2.5_v66.BIN",
        kName, "up chooses the ROM before it, and Return presses Choose, the ROM staying to be asked for");
  f12::testing::OpenChooser(input, f12::Action::ChooseRom, f12::PanelId::Machine);
  Check(input.ChosenRom() == "Rev_3.3_v74.BIN" && Press(input, PRVSLY_USAGE_DOWN).kind == f12::Outcome::Kind::None, kName,
        "it opens on the ROM in use again, and down stays on the last");
  Check(Press(input, PRVSLY_USAGE_ESCAPE).kind == f12::Outcome::Kind::Moved && input.Where() == f12::Place::Panel && !input.Choosing(), kName,
        "Escape cancels, acting on nothing");
  f12::testing::OpenChooser(input, f12::Action::ChooseRom, f12::PanelId::Machine);
  Check(input.Click({.kind = f12::Target::Kind::ChoiceRow, .option = 0, .column = 0}).kind == f12::Outcome::Kind::Moved &&
            input.ChosenRom() == "Rev_2.5_v66.BIN" && input.Click({.kind = f12::Target::Kind::Cancel}).kind == f12::Outcome::Kind::Moved &&
            !input.Choosing(),
        kName, "a click on a ROM chooses it, and one on Cancel closes the panel without acting");
  values.SetChoice(f12::Setting::Machine, 0);
  f12::testing::OpenChooser(input, f12::Action::ChooseRom, f12::PanelId::Machine);
  Check(input.ListNames().size() == 1 && input.ListNames()[0] == "Rev_1.0_v41.BIN" && !input.ListChoice().Chosen(), kName,
        "the NeXT Computer chosen, it lists the ROMs that start it, the one in use not among them");
  static_cast<void>(Press(input, PRVSLY_USAGE_ESCAPE));
  input.SetRomInUse("Rev_0.8_v31.BIN");
  f12::testing::OpenChooser(input, f12::Action::ChooseRom, f12::PanelId::Machine);
  Check(!input.ListChoice().Chosen() && input.ChosenRom().empty() && !input.CanAct() &&
            Press(input, PRVSLY_USAGE_RETURN).kind == f12::Outcome::Kind::None,
        kName, "a ROM in use the card doesn't hold chooses none, and Choose can't be pressed until one is");
  static_cast<void>(Press(input, PRVSLY_USAGE_ESCAPE));
  values.SetOn(f12::Setting::Dimension, true);
  input.SetRomInUse("ND_step1_v43.BIN");
  f12::testing::OpenChooser(input, f12::Action::ChooseDimensionRom, f12::PanelId::Machine);
  Check(input.ListNames().size() == 1 && input.ListNames()[0] == "ND_step1_v43.BIN" && input.ListNotes()[0] == "NeXTdimension" &&
            input.ChosenRom() == "ND_step1_v43.BIN",
        kName, "with a NeXTdimension chosen, the same chooser lists only its own ROM, not the machine's");
}

void TestDrag() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  input.Show(f12::PanelId::Machine);
  const f12::Control *memory = f12::ControlOf(f12::PanelId::Machine, f12::Setting::Memory);
  const f12::Control *clock = f12::ControlOf(f12::PanelId::Machine, f12::Setting::CpuClock);
  Check(input.Dragging() == nullptr && input.Drag(On(f12::PanelId::Machine, f12::Setting::Memory, 3)).kind == f12::Outcome::Kind::None, kName,
        "a pointer moved with the button held that was not pressed on a slider drags nothing");
  Check(ChangedOf(input.Click(On(f12::PanelId::Machine, f12::Setting::Memory, 1)), f12::Setting::Memory) && input.Dragging() == memory &&
            values.Choice(f12::Setting::Memory) == 1,
        kName, "a press on a slider chooses its step and starts a drag of it");
  Check(ChangedOf(input.Drag(On(f12::PanelId::Machine, f12::Setting::Memory, 3)), f12::Setting::Memory) &&
            values.Choice(f12::Setting::Memory) == 3 && ChangedOf(input.Drag(On(f12::PanelId::Machine, f12::Setting::Memory, 0)), f12::Setting::Memory) &&
            values.Choice(f12::Setting::Memory) == 0,
        kName, "the knob follows the pointer, to either side");
  Check(input.Drag(On(f12::PanelId::Machine, f12::Setting::Memory, 0)).kind == f12::Outcome::Kind::None, kName,
        "a move that stays on the step changes nothing");
  Check(input.Drag(On(f12::PanelId::Machine, f12::Setting::CpuClock, 2)).kind == f12::Outcome::Kind::None && input.Drag({}).kind == f12::Outcome::Kind::None &&
            input.Drag(On(f12::PanelId::Machine, f12::Setting::Memory, -1)).kind == f12::Outcome::Kind::None && clock != nullptr,
        kName, "it moves no other control, and a pointer on no step leaves the knob");
  input.Release({});
  Check(input.Dragging() == nullptr && input.Drag(On(f12::PanelId::Machine, f12::Setting::Memory, 4)).kind == f12::Outcome::Kind::None &&
            values.Choice(f12::Setting::Memory) == 0,
        kName, "letting go ends the drag");
  static_cast<void>(input.Click(On(f12::PanelId::Machine, f12::Setting::Model, 2)));
  Check(input.Dragging() == nullptr, kName, "a press on a control that is no slider starts none");
  static_cast<void>(input.Click(On(f12::PanelId::Machine, f12::Setting::Memory, 2)));
  input.Open();
  Check(input.Dragging() == nullptr, kName, "and the menu opened again starts without one");
}

/**
 * @brief A target on a row of the pop-up list that is up.
 * @param row The row, from `0`; `-1` for a pixel off the list.
 * @return The target.
 */
f12::Target OnRow(int row) { return {.kind = f12::Target::Kind::PopUpRow, .option = row}; }

/** @brief The time zone's pop-up list by the keyboard, by a press held over it, by a click once it is up, and the map's click. */
void TestPopUp() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kNetwork);
  const f12::Control *zone = f12::ControlOf(f12::PanelId::Network, f12::Setting::TimeZone);
  for (std::size_t tab = 0; tab < f12::kMaxFocusable && input.Focused() != zone; ++tab) {
    Press(input, PRVSLY_USAGE_TAB);
  }
  const auto last = static_cast<int>(prvsly::kNamedZones.size()) - 1;
  constexpr int kChosen = 13;
  values.SetChoice(f12::Setting::TimeZone, kChosen);
  Check(input.Focused() == zone && Press(input, PRVSLY_USAGE_SPACE).kind == f12::Outcome::Kind::Moved && input.PopUp() == zone &&
            input.PopUpLit() == std::size_t{kChosen},
        kName, "Space brings the list up with the chosen city lit");
  Press(input, PRVSLY_USAGE_DOWN);
  const std::optional<std::size_t> below = input.PopUpLit();
  Press(input, PRVSLY_USAGE_UP);
  Press(input, PRVSLY_USAGE_UP);
  Check(below == std::size_t{kChosen + 1} && input.PopUpLit() == std::size_t{kChosen - 1}, kName, "the arrows light the row below and above");
  Press(input, PRVSLY_USAGE_END);
  const std::optional<std::size_t> end = input.PopUpLit();
  Press(input, PRVSLY_USAGE_DOWN);
  Check(end == static_cast<std::size_t>(last) && input.PopUpLit() == std::size_t{0}, kName, "End lights the last row, and down from it comes round to the first");
  Press(input, PRVSLY_USAGE_UP);
  Check(input.PopUpLit() == static_cast<std::size_t>(last), kName, "and up from the first to the last");
  Check(Press(input, PRVSLY_USAGE_ESCAPE).kind == f12::Outcome::Kind::Moved && input.PopUp() == nullptr &&
            values.Choice(f12::Setting::TimeZone) == kChosen,
        kName, "Escape takes the list away and chooses nothing");
  Press(input, PRVSLY_USAGE_RETURN);
  Press(input, PRVSLY_USAGE_HOME);
  Check(ChangedOf(Press(input, PRVSLY_USAGE_RETURN), f12::Setting::TimeZone) && input.PopUp() == nullptr &&
            values.Choice(f12::Setting::TimeZone) == 0,
        kName, "Return brings it up, Home lights the first row and Return chooses it");
  Press(input, PRVSLY_USAGE_DOWN);
  Check(Press(input, PRVSLY_USAGE_TAB).kind == f12::Outcome::Kind::Moved && input.PopUp() == nullptr && input.Focused() == zone &&
            values.Choice(f12::Setting::TimeZone) == 0,
        kName, "Tab takes it away too, the focus staying on the pop-up list");
  Press(input, PRVSLY_USAGE_DOWN);
  Check(ChangedOf(input.Click(OnRow(3)), f12::Setting::TimeZone) && values.Choice(f12::Setting::TimeZone) == 3 && input.PopUp() == nullptr,
        kName, "a click on a row of a list the keyboard brought up chooses it");
  Press(input, PRVSLY_USAGE_DOWN);
  Check(input.Click(OnRow(-1)).kind == f12::Outcome::Kind::Moved && input.PopUp() == nullptr && values.Choice(f12::Setting::TimeZone) == 3,
        kName, "and one off it takes it away");

  Check(input.Click(On(f12::PanelId::Network, f12::Setting::TimeZone, -1)).kind == f12::Outcome::Kind::Moved && input.PopUp() == zone &&
            input.PopUpLit() == std::size_t{3},
        kName, "a press on the button holds the list up, the chosen city lit");
  Check(input.Drag(OnRow(5)).kind == f12::Outcome::Kind::Moved && input.PopUpLit() == std::size_t{5} &&
            input.Drag(OnRow(5)).kind == f12::Outcome::Kind::None && input.Drag(OnRow(-1)).kind == f12::Outcome::Kind::Moved &&
            !input.PopUpLit(),
        kName, "the row under the pointer is lit as it moves, none off the list");
  Check(ChangedOf(input.Release(OnRow(7)), f12::Setting::TimeZone) && values.Choice(f12::Setting::TimeZone) == 7 && input.PopUp() == nullptr,
        kName, "letting go over a row chooses it");
  static_cast<void>(input.Click(On(f12::PanelId::Network, f12::Setting::TimeZone, -1)));
  Check(input.Release(OnRow(-1)).kind == f12::Outcome::Kind::Moved && input.PopUp() == nullptr && values.Choice(f12::Setting::TimeZone) == 7,
        kName, "letting go off the list chooses nothing");

  Check(ChangedOf(input.Click(On(f12::PanelId::Network, f12::Setting::TimeZone, static_cast<int>(prvsly::kUtcZone))), f12::Setting::TimeZone) &&
            values.Choice(f12::Setting::TimeZone) == static_cast<int>(prvsly::kUtcZone) && input.PopUp() == nullptr,
        kName, "a click on the map chooses the zone it picks, with no list");
  values.ClearChoice(f12::Setting::TimeZone);
  Press(input, PRVSLY_USAGE_DOWN);
  Check(input.PopUpLit() == std::size_t{0}, kName, "an older fixed zone, no city chosen, lights the first row");
  Press(input, PRVSLY_USAGE_ESCAPE);
  Check(values.Choice(f12::Setting::TimeZone) == f12::kNoChoice, kName, "and Escape leaves it as it was");
}

void TestOffered() {
  f12::MenuValues values;
  f12::MenuInput input(values);
  input.Open();
  OpenEntry(input, kMachine);
  const f12::Control &memory = *f12::ControlOf(f12::PanelId::Machine, f12::Setting::Memory);
  Check(f12::Offered(memory, values) == 5, kName, "a control offers all its options until told fewer");
  values.SetRows(f12::Setting::Memory, 3);
  values.SetChoice(f12::Setting::Memory, 2);
  // Past the shelf, the models, the NeXTdimension switch and Choose ROM....
  Press(input, PRVSLY_USAGE_TAB);
  Press(input, PRVSLY_USAGE_TAB);
  Press(input, PRVSLY_USAGE_TAB);
  Press(input, PRVSLY_USAGE_TAB);
  Check(f12::Offered(memory, values) == 3 && input.Focused() == &memory &&
            Press(input, PRVSLY_USAGE_RIGHT).kind == f12::Outcome::Kind::None && values.Choice(f12::Setting::Memory) == 2,
        kName, "and the arrows stop at the last it offers, as the memory a NeXTstation takes");
  Check(input.Click({.kind = f12::Target::Kind::Control, .control = &memory, .option = 4}).kind == f12::Outcome::Kind::Moved &&
            values.Choice(f12::Setting::Memory) == 2,
        kName, "a click past it changes nothing");
  values.SetRows(f12::Setting::WifiNetwork, 4);
  Check(f12::Offered(*f12::ControlOf(f12::PanelId::Network, f12::Setting::WifiNetwork), values) == 4, kName,
        "a list the machine fills offers its rows");
  values.SetRows(f12::Setting::Variant, 2);
  values.SetChoice(f12::Setting::Variant, 1);
  Press(input, PRVSLY_USAGE_ESCAPE);
  OpenEntry(input, kMachine);
  Press(input, PRVSLY_USAGE_TAB);
  Check(input.Focused()->setting == f12::Setting::Variant && Press(input, PRVSLY_USAGE_DOWN).kind == f12::Outcome::Kind::None &&
            input.Click(On(f12::PanelId::Machine, f12::Setting::Variant, 3)).kind == f12::Outcome::Kind::Moved &&
            values.Choice(f12::Setting::Variant) == 1,
        kName, "the models stop at the last a NeXTcube comes in, and a click on one it doesn't changes nothing");
}

void TestLookUps() {
  const f12::Control *shelf = f12::ControlOf(f12::PanelId::Machine, f12::Setting::Model);
  const f12::Control *rom = f12::ControlOf(f12::PanelId::Info, f12::Setting::Rom);
  Check(shelf != nullptr && shelf->kind == f12::Kind::Shelf && rom != nullptr && rom->kind == f12::Kind::Reading &&
            f12::ControlOf(f12::PanelId::Info, f12::Setting::Volume) == nullptr,
        kName, "a panel's control for a value, a reading where nothing changes it, none where the panel lacks it");
  const f12::Control *eject = f12::ButtonOf(f12::PanelId::Disks, f12::Action::Eject);
  Check(eject != nullptr && eject->kind == f12::Kind::Button && f12::ButtonOf(f12::PanelId::Network, f12::Action::ScanWifi) != nullptr &&
            f12::ButtonOf(f12::PanelId::Info, f12::Action::Eject) == nullptr,
        kName, "a panel's button for an action, in a group or along its foot");
}

}  // namespace

int main() {
  TestMenu();
  TestReopen();
  TestMachinePanel();
  TestKeyboardMousePanel();
  TestShownControls();
  TestEntries();
  TestAdministrationPanel();
  TestCoolingPanel();
  TestText();
  TestEmmc();
  TestQuestions();
  TestEject();
  TestDisabledButtons();
  TestAdminPasswordRefusals();
  TestClicks();
  TestKeyWindow();
  TestMenuFocusKey();
  TestStartDiskProtection();
  TestDrag();
  TestPopUp();
  TestChooserKeys();
  TestChooserButtons();
  TestChooserClicks();
  TestNewBlankDisk();
  TestNewBlankDiskClicks();
  TestNewBlankDiskDrives();
  TestChooseRom();
  TestOffered();
  TestLookUps();
  return prvsly::test::Finish();
}
