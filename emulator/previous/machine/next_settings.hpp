/**
 * @file next_settings.hpp
 * @brief The NeXT's settings the Control Board shows and changes, read out of
 *        Previous's and written back.
 *
 * Previous keeps its settings in `ConfigureParams` and in `previous.cfg`
 * (`machine_settings.cpp`). These read the ones the menu offers in the terms
 * of `core/next/next_choices.hpp`, and write the changed ones back the way
 * Previous's own settings dialog does, but for a change that needs the NeXT
 * started again, which waits until NeXTSTEP has shut down
 * (`CloseWithSettings()`). This header names none of Previous's types, so the menu
 * and its host tests use it without Previous. The emulator and the Control Board
 * call these on the emulator's thread. The admin reads the settings the
 * emulator last published (`LatestSettings()` in `state.hpp`), and a change it
 * asks for is a request the emulator carries out (`RequestDimension()`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_PREVIOUS_MACHINE_NEXT_SETTINGS_HPP_
#define PRVSLY_EMULATOR_PREVIOUS_MACHINE_NEXT_SETTINGS_HPP_

#include "core/next/next_choices.hpp"
#include "core/next/next_images.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace prvsly::machine {

/** @brief The tests the NeXT runs as it powers on, as its ROM monitor sets them. */
struct StartupTests {
  bool memory_test = false;           ///< Previous's `bEnableDRAMTest`; off by default.
  bool extended_diagnostics = false;  ///< `bExtendedPot`; off by default.
  bool power_on_test = false;         ///< `bEnablePot`; off by default.
  bool show_display = false;          ///< `bVisible`; off by default.
  bool sound_out_test = false;        ///< `bEnableSoundTest`; off by default.
  bool loop_until_key = false;        ///< `bLoopPot`; off by default.
  bool scsi_tests = false;            ///< `bEnableSCSITest`; off by default.
  bool verbose = false;               ///< `bVerbose`; off by default.

  /**
   * @brief Whether two sets of tests are the same.
   * @param other The other set.
   * @return `true` if every test is the same in both.
   */
  bool operator==(const StartupTests &other) const = default;
};

/** @brief One of the drives the Disks panel lists, as Previous holds it. */
struct DriveSettings {
  /// What a SCSI target is, Previous's `nDeviceType`: none, a hard disk, a
  /// CD-ROM or a floppy. None by default, and always for the optical and
  /// floppy drives, which have no kind.
  next::ScsiDevice device = next::ScsiDevice::None;
  /// Whether an optical or floppy drive is connected, Previous's
  /// `bDriveConnected`; off by default, and always for a SCSI target, which
  /// its kind connects.
  bool connected = false;
  /// Whether a disk is in it, `bDiskInserted`; off by default. Its image is
  /// `image`.
  bool inserted = false;
  /// The disk's image, `szImageName`: its path as the card's root and the
  /// folders name it. Empty by default, and for a drive with no disk in it,
  /// and for an image whose path is longer than `next::kCardPathBytes` less
  /// one, which the menu leaves as it is.
  next::ImagePath image{};
  /// Whether the disk in it is write protected, `bWriteProtected`; off by
  /// default. A hard disk's restarts the NeXT; a CD-ROM's, an optical
  /// disk's or a floppy's is taken as the next disk goes in, as Previous
  /// takes it.
  bool write_protected = false;

  /**
   * @brief Whether two drives are the same.
   * @param other The other drive.
   * @return `true` if every setting is the same in both.
   */
  bool operator==(const DriveSettings &other) const = default;
};

/// Every drive the Disks panel lists, in its order: the SCSI targets, the
/// optical drives, the floppy drive (`next::kDrives`).
using Drives = std::array<DriveSettings, next::kDrives>;

/** @brief The NeXT's settings the Machine, Startup and Disks panels show. */
struct NextSettings {
  /// The machine, its place in `next::kMachines`; the NeXT Computer, `0`, by
  /// default and for settings that describe none of them.
  std::size_t machine = 0;
  /// The memory, its place in `next::kMemorySizes`; none by default and for
  /// banks laid out otherwise than the machine's sizes, which writing leaves
  /// as they are.
  std::optional<std::size_t> memory{};
  /// Whether a cube holds a NeXTdimension in slot 2, Previous's
  /// `Dimension.board[0].bEnabled`; off by default and always for a station.
  bool dimension = false;
  /// The board's memory, its place in the F12 slider's 4, 16, 32 and 64 MB;
  /// none for banks laid out otherwise, which writing leaves as they are.
  std::optional<std::size_t> dimension_memory{};
  /// The mouse's speed, its place in `next::kMouseSpeeds`; Normal, `2`, by
  /// default.
  std::size_t mouse_speed = 2;
  bool swap_command_alternate = false;  ///< Previous's `bSwapCmdAlt`; off by default.
  bool ethernet_connected = false;      ///< `bEthernetConnected`; off by default.
  bool variable_speed = false;          ///< `bRealtime`; off by default.
  /// The processor's clock, its place in `next::kCpuClocks`, Previous's
  /// `nCpuFreq`; none by default and for a clock that is neither the
  /// machine's own nor one of the steps, such as the admin's 20 MHz, which
  /// writing leaves as it is. A new machine without one takes its own clock.
  std::optional<std::size_t> cpu_clock{};
  /// What the NeXT starts from, its place in `next::kStartDevices`; the ROM
  /// monitor, `0`, by default.
  std::size_t start_from = 0;
  StartupTests tests{};  ///< The power-on tests; all off by default.
  Drives drives{};       ///< The drives; each at its default, none and empty, by default.
  /// A ROM chosen for the machine (Choose ROM...), its path as Previous's
  /// settings hold it, from the card's root. Empty, the default and as
  /// `ReadNextSettings()` gives it, for none, which leaves the machine on the
  /// ROM it has, and a new machine on the card's ROM of its kind.
  next::ImagePath rom{};
  /// A ROM chosen for the NeXTdimension, in the same form as `rom`. Empty
  /// leaves the board on the ROM it has or the card's NeXTdimension ROM.
  next::ImagePath dimension_rom{};

  /**
   * @brief Whether two sets of settings are the same.
   * @param other The other set.
   * @return `true` if every setting is the same in both.
   */
  bool operator==(const NextSettings &other) const = default;
};

/**
 * @brief The settings the NeXT starts with next, as the menu shows them:
 *        those an earlier close of the menu held for its next start where
 *        there are any, Previous's own otherwise.
 * @return Them.
 */
NextSettings ReadNextSettings();

/** @brief What the Control Board does as it closes, after the NeXT's settings it
 *         chose. */
enum class AfterSettings : std::uint8_t {
  Nothing,      ///< It only closes: Hide, Escape or F12; the default.
  RestartNext,  ///< Restart NeXT: the NeXT is switched off and on again (`prvsly_next_request_restart()`).
  RestartPi,    ///< Restart Previously: the Pi restarts (`prvsly_next_request_power(PRVSLY_POWER_RESTART)`).
  PowerOffPi,   ///< Power Off: the Pi switches off (`prvsly_next_request_power(PRVSLY_POWER_OFF)`).
};

/**
 * @brief Writes the NeXT's settings the Control Board chose as it closes, where
 *        they differ from those it showed, and then asks for what it closes
 *        with.
 *
 * A new machine first takes Previous's defaults for it, with the largest
 * memory it takes, and forgets every ROM, as the admin does when a machine is
 * chosen, so it starts on the card's ROM of its kind and `previous.cfg` names
 * no ROM afterwards (`ForgetRoms()` in `machine_internal.hpp`); the memory
 * chosen then replaces that where the machine takes it. A ROM chosen goes
 * into the setting of the machine's kind, the new machine's where the
 * machine changed too, and `previous.cfg` then names it (`SetRom()` in
 * `machine_internal.hpp`).
 *
 * A change that needs the NeXT started again, such as another machine, its
 * memory, Variable Speed, the CPU clock, Start From, a power-on test or a
 * hard disk, is
 * never put into effect on a NeXT that runs. The settings then wait for its
 * next start, saved in `previous.cfg`, and the rest of the change with them.
 * What happens next depends on @p after:
 *
 * - `AfterSettings::Nothing`: the NeXT's power key is pressed, NeXTSTEP shuts
 *   down, and the NeXT starts again with the settings once it has switched
 *   itself off. Where it doesn't within two minutes, the settings wait for
 *   its next start.
 * - `AfterSettings::RestartNext`: the NeXT is switched off and on at once,
 *   with the settings, in one reset; NeXTSTEP is not shut down.
 * - `AfterSettings::RestartPi` and `AfterSettings::PowerOffPi`: NeXTSTEP
 *   shuts down first, and then the Pi restarts or switches off; it starts
 *   with the settings from `previous.cfg`.
 *
 * A change the running NeXT can take is put into effect at once, as
 * Previous's own dialog does: a CD-ROM, an optical disk or a floppy taken out
 * and put in, the mouse and the keys. Where the NeXT doesn't run, every
 * change is put into effect at once, and one that needs the NeXT started
 * starts it. With `AfterSettings::RestartNext` such a change waits for the
 * restart instead, so the NeXT starts once, with it, whether it ran or not.
 *
 * @param chosen The settings the menu chose; a memory or a machine out of
 *        range leaves that setting as it is. A disk is taken out where
 *        `inserted` is off, and put in where `inserted` is on with another
 *        `image` than the drive holds, the one in it taken out first.
 * @param shown The settings the menu opened with (`ReadNextSettings()`).
 * @param after What the menu closes with; `AfterSettings::Nothing` asks for
 *        nothing more than the settings need.
 */
void CloseWithSettings(const NextSettings &chosen, const NextSettings &shown, AfterSettings after);

/** @brief A NeXTdimension change the admin asks for (`RequestDimension()`). */
struct DimensionChange {
  /// Whether a cube holds the board; `false`, none, by default.
  bool enabled = false;
  /// The board's memory, as `NextSettings::dimension_memory`; none, the
  /// default, leaves it as it is.
  std::optional<std::size_t> memory{};
  /// The board's ROM, as `NextSettings::dimension_rom`; empty, the default,
  /// for the ROM it has or the card's NeXTdimension ROM.
  next::ImagePath rom{};
};

/**
 * @brief Asks the emulator to switch the NeXTdimension on or off, with its
 *        memory and ROM, through the Control Board's settings path
 *        (`CloseWithSettings()`); any core may ask.
 *
 * The admin asks (`POST /api/test/dimension`). The emulator's next tick takes
 * it up as the menu's Machine panel changes the board: a NeXT that runs is
 * asked to switch itself off, NeXTSTEP shuts down, and the NeXT starts again
 * with the board (`AfterSettings::Nothing`). While the NeXT doesn't run,
 * the next round of a wait takes it up and the Pi restarts with it
 * (`AfterSettings::RestartPi`), so a board that keeps Previous from running
 * can be switched off. `previous.cfg` gets the board as asked, even where
 * Previous switched it off in memory for a missing ROM.
 *
 * @param change The board's state, memory and ROM.
 * @return `true` once it is asked; `false` while an earlier one waits.
 */
bool RequestDimension(const DimensionChange &change);

/**
 * @brief The ROM file a machine starts from: the one Previous runs on for the
 *        machine it runs, and for another the card's newest of its kind, which
 *        choosing that machine gives it (`CloseWithSettings()`).
 * @param machine The machine's place in `next::kMachines`; one out of range
 *        is the machine Previous runs.
 * @return Its name without its folder; empty where the card has none of its
 *         kind. Valid until Previous's settings or the card's ROMs change.
 */
std::string_view RomNameFor(std::size_t machine);

/**
 * @brief The NeXTdimension ROM the board uses, or the card's newest one where
 *        its setting names no file that is there.
 * @return Its name without its folder; empty where the card has none.
 */
std::string_view DimensionRomName();

/**
 * @brief Sets the machine for the system a card's first start fetched, in
 *        Previous's settings before the NeXT starts for the first time
 *        (`RunFirstStart()` in `machine_internal.hpp`): a NeXTstation, which
 *        every NeXT system starts on, on the card's ROM of its kind as a new
 *        machine is (`ForgetRoms()`), starting from SCSI Disk, with the disk
 *        as the hard disk of SCSI target `next::kStartTarget`.
 * @param disk The disk's path as Previous's settings hold it, at most
 *        `next::kCardPathBytes` less one characters; a longer one leaves the
 *        target without a disk.
 */
void SetFirstStartMachine(std::string_view disk);

/**
 * @brief `previous.cfg`'s text as it stands on the card now, which another
 *        writer, such as the admin's `POST /api/machine`, may have changed
 *        since Previous read it.
 *
 * It reads holding the turn at the files both the admin and the emulator
 * write (`core/storage/shared_files.hpp`), so the caller holds no turn of its
 * own.
 *
 * @return Its bytes; empty where it is not there or cannot be read.
 */
std::string SettingsFileText();

/**
 * @brief The ROM file Previous starts the machine it is set to with.
 * @return Its name without its folder; valid until Previous's settings
 *         change.
 */
std::string_view RomName();

}  // namespace prvsly::machine

#endif  // PRVSLY_EMULATOR_PREVIOUS_MACHINE_NEXT_SETTINGS_HPP_
