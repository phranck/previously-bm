/**
 * @file menu_structure.hpp
 * @brief The Cockpit as data: its entries, its panels, their groups and
 *        controls, and the questions it asks.
 *
 * The structure is the menu phranck approved on October 30, 2026, with the
 * Administration panel he approved on November 20, 2026, the Cooling panel
 * of #258 and the Keyboard & Mouse panel of #800
 * (`docs/f12-mockup/desk.html`): a menu of up to fifteen entries at the upper
 * left, eleven of which open a panel beside it, and one of which, Restart NeXT,
 * asks an attention panel first, as the Disks panel's Eject does. The
 * Cooling entry is there only on a board with a fan connector
 * (`Shown::FanConnector`), and eMMC-Memory only on mounted eMMC. Each
 * control names the value it reads and writes (`Setting`)
 * and what a change does (`Effect`), and leaves where the value lives to the
 * menu's panels in the kernel (P068), which bind each `Setting` to Previous's
 * configuration or to Previously's settings. Drawing (`interface/nextstep/`)
 * and input are apart from it, so its host tests need no picture.
 *
 * Pure computation, the host tests (`scripts/build/host_tests.mk`) cover it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_F12_MENU_STRUCTURE_HPP_
#define PRVSLY_INTERFACE_F12_MENU_STRUCTURE_HPP_

#include "core/network/wifi_config.hpp"
#include "core/next/next_choices.hpp"
#include "interface/admin-access/password.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::f12 {

/// The most bytes an entry's text holds: `512`, `admin::kPasswordBytesMax`,
/// the longest admin password with every code point in UTF-8's widest form,
/// and more than a Wi-Fi password, a network's name or a country code take
/// (`Control::length_max`).
constexpr std::size_t kTextMax = admin::kPasswordBytesMax;

/** @brief What a change of a control does, and when. */
enum class Effect : std::uint8_t {
  /// Nothing: a reading, which shows a value and changes none, or the list
  /// that chooses which drive the Disks panel shows. The default.
  None,
  /// The change takes effect at once, the NeXT running on.
  AtOnce,
  /// The NeXT is switched off and on again: a cold reset, as a change of
  /// machine, ROM or memory needs.
  RestartsNext,
  /// As `RestartsNext` for a hard disk, and at once for a CD-ROM, an
  /// optical disk or a floppy: what a disk change does depends on the drive.
  RestartsNextForHardDisk,
  /// Previously takes the change after it restarts: the sound output, the
  /// boot screen, the Network panel's connection, time zone and whether it
  /// applies to NeXTSTEP, and the
  /// Administration panel's web UI and its address are read once, as it
  /// starts, and the firmware reads the Machine panel's ARM boost from
  /// `config.txt` as the Pi starts. The Administration panel's UTCP and the
  /// Cooling panel's fan, which the Pi reads every few seconds, use `AtOnce`
  /// instead.
  AfterRestart,
  /// A button, which does something and holds no value (`Action`).
  Action,
};

/** @brief What a control is, and so how it is drawn and used. */
enum class Kind : std::uint8_t {
  /// A value shown, as `nx-field` draws it, or as a row of lamps (`nx-leds`)
  /// or a chart of them (`nx-chart`) where the layout has one for it; it
  /// takes no focus.
  Reading,
  /// A switch, on or off; Space turns it over.
  Switch,
  /// Radio buttons, one of `Control::options` chosen; the arrow keys move
  /// the choice.
  Radio,
  /// A slider over `Control::options`, its figure beside it; the arrow keys
  /// move it a step.
  Slider,
  /// A shelf of things, each a picture with its name under it, one of
  /// `Control::options` chosen; the arrow keys move the choice.
  Shelf,
  /// A selection list, its rows `Control::options` or filled at run time;
  /// the arrow keys move the choice, and Return, Space or a click on the
  /// chosen row takes it again.
  List,
  /// A pop-up list, a button naming the one of `Control::options` chosen:
  /// a press holds the list up and a release over an option chooses it;
  /// Return, Space or an arrow key brings it up for the keyboard, whose arrows
  /// then move, Return or Space choose, and Escape or Tab take it away. The
  /// Network panel's time zone, which a click on its map chooses too.
  PopUp,
  /// A text entry.
  Entry,
  /// A push button, which Return or Space presses (`Control::action`).
  Button,
};

/**
 * @brief Every value the menu shows or changes, named apart from where it
 *        lives.
 *
 * P068 binds each to Previous's configuration (`ConfigureParams`), to a key
 * of Previously's settings (`core/settings/settings.h`) or to a file.
 */
enum class Setting : std::uint8_t {
  None,                  ///< No value: a button. The default.
  Product,               ///< The portrait's caption, a reading: the product's name, as `Previously BM`.
  Version,               ///< The product's release, a reading.
  Machine,               ///< Which of the seven NeXTs runs, its place in `next::kMachines`, as `Model` and `Variant` choose it.
  Model,                 ///< Which board, its place in `next::kModels`: the NeXT Computer, the NeXTcube or the NeXTstation.
  Variant,               ///< Which of the board's models, its place in `next::kVariants`: Standard, Turbo, Color or Turbo Color.
  Rom,                   ///< The ROM file the machine starts from.
  Memory,                ///< The NeXT's memory, 8 to 128 MB.
  SwapCommandAlternate,  ///< Command and Alternate swapped.
  MouseSpeed,            ///< How fast the mouse moves, five steps.
  Dimension,             ///< Whether the cube holds a NeXTdimension.
  DimensionProcessor,    ///< The board's i860XR at 33 MHz, a reading.
  DimensionMemory,       ///< The board's memory, 4, 16, 32 or 64 MB.
  DimensionRom,          ///< The ROM file the NeXTdimension starts from.
  EthernetConnected,     ///< The NeXT's Ethernet.
  VariableSpeed,         ///< Previous's variable speed.
  /// The processor's clock, Original or one of the faster steps, its place in
  /// `next::kCpuClocks`; as many as the Pi keeps up with can be chosen
  /// (`next::CpuClocksFor()`).
  CpuClock,
  ArmBoost,              ///< Whether the ARM runs at 1800 MHz from the next start, `config.txt`'s boost line (`prvsly_arm_boost()`).
  Speed,                 ///< How fast the NeXT runs against the real one, a reading.
  Display,               ///< The display's size and refresh rate, a reading.
  Address,               ///< The Pi's address and connection, a reading.
  Board,                 ///< Which Raspberry Pi this is, a reading.
  CockpitVersion,        ///< The Cockpit's own release, a reading.
  ArmClock,              ///< The ARM's current clock in MHz.
  Temperature,           ///< The chip's temperature in degrees Celsius.
  Power,                 ///< The firmware's raw throttling bits.
  MemoryAvailable,       ///< Available and total memory in MB.
  CardSpace,             ///< Free and total card space and its used share.
  Uptime,                ///< The board's uptime.
  LoadAverage,           ///< The load over 1, 5 and 15 minutes.
  Core0,                 ///< Core 0's busy share.
  Core1,                 ///< Core 1's busy share.
  Core2,                 ///< Core 2's busy share.
  Core3,                 ///< Core 3's busy share.
  EmulatorActivity,      ///< The emulator's busy share and memory.
  StartFrom,             ///< What the NeXT starts from.
  MemoryTest,            ///< The power-on memory test.
  ExtendedDiagnostics,   ///< The extended power-on diagnostics.
  PowerOnTest,           ///< The power-on test.
  ShowDisplay,           ///< The display shown during the tests.
  SoundOutTest,          ///< The sound out test.
  LoopUntilKey,          ///< The tests looped until a key.
  ScsiTests,             ///< The SCSI tests.
  Verbose,               ///< Show ROM Monitor: the ROM monitor's window through the start, Previous's `bVerbose`; off on a new card.
  PictureSize,           ///< The picture's share of the screen, 80 to 100 %.
  Resolution,            ///< The display's mode.
  BootScreen,            ///< The boot screen, the emulated NeXT on a gradient while it starts, on or off.
  BootScreenSeconds,     ///< How long the boot screen's photo stands, 1 to 10 seconds.
  /// The layout the menu's text entries type with, its place in
  /// `input::kLayoutNames` (`PRVSLY_SETTING_KEYBOARD`).
  Keyboard,
  Volume,                ///< The volume, off to 100 %.
  Output,                ///< Where the sound goes.
  SoundPlaying,          ///< The output that plays now, and its name.
  Connection,            ///< Off, Ethernet or Wi-Fi.
  WebUi,                 ///< The web UI, the HTTP admin, on or off.
  Utcp,                  ///< The UTCP endpoint in every build, on or off.
  AdminAddress,          ///< The admin's address shown at each start, on or off.
  TimeZone,              ///< The time zone, one of `kNamedZones` by its city, or a fixed offset an older setting names.
  TimeZoneNextstep,      ///< Whether the time zone is applied to NeXTSTEP as it starts, on or off.
  WifiNetwork,           ///< The Wi-Fi network chosen from those in reach.
  WifiName,              ///< The Wi-Fi network's name.
  WifiPassword,          ///< Its password.
  WifiCountry,           ///< The country code its channels follow.
  Drive,                 ///< Which drive the Disks panel shows.
  DriveDisk,             ///< The disk in the drive shown, a reading.
  DriveKind,             ///< A SCSI target's kind.
  DriveConnected,        ///< An optical or floppy drive connected.
  WriteProtected,        ///< The disk in the drive write protected.
  /// The new admin password as typed, never saved, and the note under its
  /// entry that says how the request stands (`MenuTexts::notes`).
  AdminPassword,
  AdminPasswordAgain,    ///< The new admin password typed again, never saved.
  /// How the fan runs: Hold Temperature, the default, or On/Off, its place in
  /// `FanMode` (`PRVSLY_SETTING_FAN`).
  Fan,
  /// The temperature Hold Temperature holds, 40 to 80 degrees Celsius in
  /// steps of 5 (`PRVSLY_SETTING_FAN_TARGET`).
  FanTarget,
  /// The temperature On/Off switches the fan on at, 40 to 80 degrees Celsius
  /// in steps of 5 (`PRVSLY_SETTING_FAN_ON_TEMP`).
  FanOnTemp,
  /// The temperature On/Off switches the fan off at, 35 to 75 degrees Celsius
  /// in steps of 5 and always below `FanOnTemp` (`PRVSLY_SETTING_FAN_OFF_TEMP`);
  /// the last.
  FanOffTemp,
  EmmcMode,     ///< FAT32, one native disk or several.
  EmmcSize,     ///< Index into the tested disk sizes.
  EmmcCount,    ///< Number of disks minus two.
  EmmcCapacity, ///< Physical capacity.
  EmmcStart,    ///< Previously including the leading gap.
  EmmcFree,     ///< Unallocated space.
  EmmcIds,      ///< Assigned SCSI targets.
  EmmcUsed,     ///< Size of the new partition.
  EmmcLeft,     ///< Unallocated after the previewed change.
};

/// How many values `Setting` names, `None` included: one more than its last,
/// `EmmcLeft`. A table of every value has this many rows.
constexpr std::size_t kSettings = static_cast<std::size_t>(Setting::EmmcLeft) + 1;

/** @brief What a button or a menu entry does. */
enum class Action : std::uint8_t {
  None,               ///< Nothing: a control that holds a value. The default.
  InsertDisk,         ///< Insert Disk..., asking for an image from the disks folder.
  NewBlankDisk,       ///< New Blank Disk..., asking for a size.
  Eject,              ///< The disk out of the drive shown.
  ChooseRom,          ///< Choose ROM..., asking for a file from the roms folder.
  ChooseDimensionRom, ///< The same for the NeXTdimension's own ROMs.
  PlayNextTone,       ///< The test tone through the NeXT's own sound.
  PlayTestTone,       ///< The 440 Hz test tone straight to the output.
  ScanWifi,           ///< The Wi-Fi networks in reach looked for.
  RestartNext,        ///< The NeXT switched off and on, after a question.
  RestartPreviously,  ///< The Pi restarted, once the NeXT has asked itself and shut down.
  PowerOff,           ///< The Pi shut down for the power to go, once the NeXT has asked itself and shut down.
  Hide,               ///< The menu closed, as F12 or Escape close it.
  SetAdminPassword,   ///< The admin password replaced by the two entries' text, after a question.
  /// The alert Set Password... shows in place of its question where the two
  /// entries differ; its OK closes it and does nothing more.
  AdminPasswordsDiffer,
  ApplyEmmc,    ///< Confirm allocation.
  CancelEmmc,   ///< Close without allocating.
};

/**
 * @brief Whether an action opens a ROM chooser.
 * @param action The action to check.
 * @return `true` for Choose ROM... for the machine or its NeXTdimension.
 */
[[nodiscard]] constexpr bool IsRomChooser(Action action) { return action == Action::ChooseRom || action == Action::ChooseDimensionRom; }

/** @brief When a control is there; it is left out otherwise. */
enum class Shown : std::uint8_t {
  Always,            ///< Always. The default.
  ScsiDrive,         ///< While the Disks panel shows a SCSI target.
  OtherDrive,        ///< While it shows an optical or floppy drive.
  ResolutionChoice,  ///< Where the resolution setting applies (`prvsly_display_resolution_choice()`).
  Cube,              ///< A NeXT Computer or NeXTcube, which has a NeXTbus.
  Dimension,         ///< While the cube chosen holds a NeXTdimension.
  /// On a board that boosts and whose `config.txt` has the boost line to turn
  /// (`prvsly_arm_boost()` other than `PRVSLY_ARM_BOOST_NONE`).
  ArmBoost,
  /// On a board with a fan connector, a Pi 5 or a CM5 (`prvsly_fan_connector()`):
  /// the Cooling panel's menu entry (`Entry::shown`).
  FanConnector,
  Embedded,     ///< Mounted eMMC only.
  Native,       ///< Either native mode.
  Multiple,     ///< More than one native disk.
};

/** @brief When a control can be used; it is drawn disabled otherwise. */
enum class Enabled : std::uint8_t {
  Always,       ///< Always. The default.
  DiskInDrive,  ///< While the drive the Disks panel shows has a disk in it: Eject.
  /// While New Blank Disk... makes disks for the drive the Disks panel shows,
  /// which it does for a SCSI target and a floppy drive and not for an optical
  /// drive (`next::BlankKindFor()`).
  BlankDiskDrive,
  /// While the drive the Disks panel shows is not the hard disk the NeXT
  /// starts from (`IsStartDisk()`), or is and is write protected: Write
  /// Protected. The NeXT's disk check stalls at "Checking disk" on a write
  /// protected start disk, so the switch is not offered there, and it stays
  /// usable while on so such a disk can be unprotected.
  NotStartDisk,
  /// While the Custom Boot-Screen switch is on (`Setting::BootScreen`): the
  /// Duration slider, which sets how long a boot screen that shows stands.
  BootScreenOn,
  /// While the Variable Speed switch is off (`Setting::VariableSpeed`): the
  /// CPU Clock slider. At variable speed the NeXT's clock follows the Pi's
  /// time, so Previous's own System dialog names it `variable` then
  /// (`dlgSystem.c`) and no clock is chosen.
  FixedSpeed,
  /// While the Cooling panel's fan holds a temperature (`FanMode::Hold`): the
  /// Target slider.
  FanHold,
  /// While the Cooling panel's fan switches on and off (`FanMode::OnOff`):
  /// the On and Off sliders.
  FanOnOff,
  /// While both admin password entries hold at least
  /// `admin::kPasswordShortest` code points (`AdminPasswordsLongEnough()` in
  /// `admin_password.hpp`): Set Password....
  AdminPasswordLength,
  CanChoose,    ///< Unallocated eMMC space.
  CanApply,     ///< A feasible preview.
};

/** @brief One control: a reading, a switch, a choice, an entry or a button. */
struct Control {
  Kind kind = Kind::Reading;     ///< What it is; a reading by default.
  /// Its label, as the mockup writes it: a switch's or button's own text,
  /// the word before a reading or an entry; empty for none, the default.
  std::string_view label{};
  Setting setting = Setting::None;  ///< The value it shows or changes; none by default.
  Effect effect = Effect::None;     ///< What a change does; nothing by default.
  /// The choices of a radio group, a slider, a shelf, a list or a pop-up list,
  /// in order, each as shown; a slider's figure beside it. Empty by default,
  /// and for a list filled at run time.
  std::span<const std::string_view> options{};
  /// A slider's tick marks, one a step and empty for an unmarked step;
  /// empty by default and for every other kind.
  std::span<const std::string_view> ticks{};
  /// What a slider's unit says beside its trough; empty by default.
  std::string_view unit{};
  Action action = Action::None;  ///< What a button does; nothing by default.
  Shown shown = Shown::Always;   ///< When it is there; always by default.
  /// When it can be used: a disabled control takes neither the focus nor a
  /// click, and a button or a switch is drawn with gray words (`IsEnabled()`);
  /// always by default.
  Enabled enabled = Enabled::Always;
  /// The most bytes an entry's text takes as it is typed, from `1`: the
  /// network name's `kSsidBytesMax`, the country's `kWifiCountryBytes`, the
  /// Wi-Fi password's `kWifiPasswordBytesMax`; `kTextMax`, the default, for
  /// the admin password and every other kind, which types nothing.
  std::size_t length_max = kTextMax;
  /// The most Unicode code points an entry's text takes as it is typed, from
  /// `1`, which `length_max` bounds as well: the admin password's
  /// `admin::kPasswordLongest`. `0`, the default, counts none, so only
  /// `length_max` applies.
  std::size_t code_points_max = 0;
};

/** @brief A group of controls under a legend, as the kit's `fieldset.group`. */
struct Group {
  /// Its legend; empty for one shown without a frame, such as the Network
  /// panel's address. The Disks panel's drive group shows the chosen drive's
  /// name instead (`named_by`).
  std::string_view legend{};
  /// The value whose text stands as the legend instead, `Setting::Drive` for
  /// the drive group; `Setting::None`, the default, for `legend`.
  Setting named_by = Setting::None;
  std::span<const Control> controls{};  ///< Its controls, in order; none by default.
};

/** @brief The panels, in stable ID order. */
enum class PanelId : std::uint8_t {
  Info,     ///< What this is and how it runs.
  Disks,    ///< Every drive the NeXT has, and what is in it.
  Machine,  ///< Which NeXT, its ROM and memory, and how it is used.
  Startup,  ///< What the NeXT starts from, what it tests first, and the boot screen.
  Display,  ///< How large the picture is, and the mode the screen runs in.
  Sound,    ///< How loud, and where it goes.
  /// The keyboard layout the menu types with, the NeXT's Command and
  /// Alternate, and the mouse's speed.
  KeyboardMouse,
  Network,  ///< How the Pi is connected, Wi-Fi, the time zone.
  /// How the admin is reached, the web UI, its address at each start and
  /// UTCP, and its password.
  Administration,
  /// How the fan runs, the temperature it holds or the two it switches on and
  /// off at, only on a board
  /// with a fan connector (`Shown::FanConnector`); the last.
  Cooling,
  Emmc,         ///< eMMC-Memory.
};

/// How many panels `PanelId` names: one more than its last, `Emmc`.
/// A table of every panel's layout has this many rows (`Panels()`).
constexpr std::size_t kPanelCount = static_cast<std::size_t>(PanelId::Emmc) + 1;

/**
 * @brief One panel: its groups and its buttons. Its notes, the one under the
 *        groups and those under its switches, are the mockup's words in its
 *        layout (`menu_layout.hpp`).
 */
struct Panel {
  PanelId id = PanelId::Info;      ///< Which panel; Info by default.
  std::string_view title{};        ///< Its title bar's text; empty by default.
  std::span<const Group> groups{}; ///< Its groups, in order; none by default.
  std::span<const Control> buttons{};  ///< The buttons along its foot, left to right; none by default.
};

/** @brief One entry of the menu: it opens a panel or does something. */
struct Entry {
  std::string_view label{};        ///< Its text, as the mockup writes it; empty by default.
  std::optional<PanelId> opens{};  ///< The panel it opens; none for an action.
  Action action = Action::None;    ///< What it does when it opens none; nothing by default.
  /// When it is in the menu: `Shown::Always`, the default, or
  /// `Shown::FanConnector` or `Shown::Embedded` for optional hardware. An entry left out takes no room, so
  /// the entries under it move up (`ShownEntriesOf()` in `menu_input.hpp`).
  Shown shown = Shown::Always;
};

/// The safe answer's button, left of the acting one: `"Cancel"`, the kit's
/// word, which every question the menu asks has.
constexpr std::string_view kCancel = "Cancel";

/** @brief An attention panel: a question the menu asks before it acts, or a
 *         message why the NeXT stopped (`menu_message.hpp`). */
struct Question {
  Action action = Action::None;    ///< The entry it asks for; nothing by default and for a message.
  std::string_view name{};         ///< Its title, the entry's own words; empty by default.
  std::string_view text{};         ///< Its first paragraph, what happens; empty by default.
  std::string_view warning{};      ///< Its second paragraph, what is lost or a message's way on; empty by default.
  std::string_view confirm{};      ///< Its acting button's text, at the right; empty by default.
  /// The other button's text, left of it; `kCancel` by default, and empty for
  /// an alert, which has the acting button alone.
  std::string_view safe = kCancel;
  /// Whether Return presses the acting button, which then carries the
  /// Return-key symbol: `false`, the default, for the menu's questions, whose
  /// actions cost something that does not come back, as the kit's
  /// `dangerous` has it; `true` for a message and an alert.
  bool returns = false;
};

/// How many of the menu's entries act rather than open a panel: `4`, Restart
/// NeXT, Restart Previously, Power Off and Hide, the last four.
constexpr std::size_t kActingEntries = 4;

/// How many entries the menu has: one for each of the `kPanelCount` panels
/// and the `kActingEntries` after them, the Cooling entry among them whether
/// it is shown or not. A table of every entry, as the picture's, has this
/// many rows (`Entries()`).
constexpr std::size_t kEntryCount = kPanelCount + kActingEntries;

/**
 * @brief The menu's entries, from the top.
 * @return The `kEntryCount` entries: Info followed by the panels in alphabetical order,
 *         Restart NeXT, Restart Previously, Power Off and Hide, whether each
 *         is shown or not (`Entry::shown`).
 */
std::span<const Entry> Entries();

/**
 * @brief The panels, in stable ID order.
 * @return The `kPanelCount` panels, `PanelId`'s order.
 */
std::span<const Panel> Panels();

/**
 * @brief One panel.
 * @param id Which, any `PanelId`.
 * @return The panel.
 */
const Panel &PanelOf(PanelId id);

/**
 * @brief The control of a panel that shows a value.
 * @param panel The panel.
 * @param setting The value, other than `Setting::None`.
 * @return The control that changes it, or where none does, the reading of
 *         it; none where the panel has neither.
 */
const Control *ControlOf(PanelId panel, Setting setting);

/**
 * @brief The drives the Disks panel lists, by their names.
 * @return The `next::kDrives` names, from the top: `"SCSI Disk 0"` to
 *         `"SCSI Disk 6"`, `"Optical Drive 0"` and `"Optical Drive 1"`, and
 *         `"Floppy Drive"`. A notification of a missing disk names its drive so.
 */
std::span<const std::string_view> DriveNames();

/**
 * @brief Whether a row of the Disks panel's list is a SCSI target.
 * @param drive The row, from `0`.
 * @return `true` for the first `next::kScsiTargets` rows, whose kind is
 *         chosen (`Shown::ScsiDrive`); `false` for the optical and floppy
 *         drives after them and for a row out of range.
 */
constexpr bool IsScsiDrive(int drive) { return drive >= 0 && static_cast<std::size_t>(drive) < next::kScsiTargets; }

/**
 * @brief Whether a row of the Disks panel's list is the hard disk the NeXT
 *        starts from.
 * @param start_from The Startup panel's choice of what the NeXT starts from,
 *        its place in `next::kStartDevices`.
 * @param drive The row, from `0`, any.
 * @param kind The row's kind, its place in `next::kScsiKinds`.
 * @return `true` where the NeXT starts from the SCSI disk
 *         (`next::BootDevice::ScsiDisk`), the row is the SCSI target it starts
 *         from (`next::kStartTarget`) and the kind is a hard disk; `false`
 *         for every other device, row and kind.
 */
constexpr bool IsStartDisk(int start_from, int drive, int kind) {
  return start_from == static_cast<int>(next::StartDeviceOf(next::BootDevice::ScsiDisk)) && drive >= 0 &&
         static_cast<std::size_t>(drive) == next::kStartTarget &&
         kind == static_cast<int>(next::ScsiKindOf(next::ScsiDevice::HardDisk));
}

}  // namespace prvsly::f12

#endif  // PRVSLY_INTERFACE_F12_MENU_STRUCTURE_HPP_
