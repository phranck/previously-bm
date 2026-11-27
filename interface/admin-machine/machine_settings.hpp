/**
 * @file machine_settings.hpp
 * @brief What a machine is in `previous.cfg`'s own keys, and what a set of
 *        those keys says about the machine.
 *
 * `SettingsOf()` is the machine as the keys that differ between machines,
 * which is also what a file is matched against to name the machine it holds.
 * `WrittenFor()` adds what is written when the machine starts but makes no
 * other machine of it. `Describe()` reads the facts a person is told back out
 * of such keys, whether they came from `SettingsOf()` or from the file, so
 * the shelf and the info window say the same about the same machine.
 *
 * Pure, so `machine_settings_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_MACHINE_MACHINE_SETTINGS_HPP_
#define PRVSLY_INTERFACE_ADMIN_MACHINE_MACHINE_SETTINGS_HPP_

#include "core/settings/config_text.hpp"
#include "interface/admin-machine/machine_catalogue.hpp"

#include <array>
#include <cstdint>
#include <string_view>

namespace prvsly::admin {

/// The section of the floppy drives: `"Floppy"`.
inline constexpr std::string_view kFloppySection = "Floppy";
/// The section of the magneto-optical drives: `"MagnetoOptical"`.
inline constexpr std::string_view kOpticalSection = "MagnetoOptical";
/// The section of the network: `"Ethernet"`.
inline constexpr std::string_view kEthernetSection = "Ethernet";
/// The section of the printer port: `"Printer"`.
inline constexpr std::string_view kPrinterSection = "Printer";
/// The section of the window Previous draws in: `"Screen"`.
inline constexpr std::string_view kScreenSection = "Screen";
/// The section of the power-on tests: `"Boot"`.
inline constexpr std::string_view kBootSection = "Boot";

/// The word Previous writes for a true flag: `"TRUE"`. A flag is read as true
/// for this word in any case and with blanks around it, and false otherwise.
inline constexpr std::string_view kTrueWord = "TRUE";
/// The word Previous writes for a false flag: `"FALSE"`.
inline constexpr std::string_view kFalseWord = "FALSE";

/// How many floppy drives Previous keeps in its file: `4`. One is written as
/// there where the machine has a floppy, the rest as absent.
inline constexpr std::size_t kFloppyDrivesInFile = 4;

/**
 * @brief A flag, as the Python admin's `_bool()` reads one.
 * @param settings The settings.
 * @param section The section.
 * @param key The key.
 * @return `true` where the value is `kTrueWord` in any case with blanks around
 *         it, `false` for any other value and for no value.
 */
[[nodiscard]] bool FlagOf(const Settings &settings, std::string_view section, std::string_view key);

/**
 * @brief A number, as the Python admin's `_int()` reads one.
 * @param settings The settings.
 * @param section The section.
 * @param key The key.
 * @param fallback What to answer where there is no value or it is no whole
 *        number as `ReadWhole()` reads it.
 * @return The number or @p fallback.
 */
[[nodiscard]] std::int64_t IntegerOf(const Settings &settings, std::string_view section, std::string_view key, std::int64_t fallback);

/**
 * @brief What a machine is, as the keys that differ between machines.
 *
 * Forty-one keys, in this order: eleven in `kSystemSection` (the type, the
 * processor level and its clock, the floating point unit, the turbo and color
 * boards, the clock chip, the SCSI chip, the NeXTbus chip, the DSP and its
 * memory), sixteen in `kDimensionSection` (for each of the three boards
 * whether it is seated and its four banks, then the console's slot), five in
 * `kMemorySection` (the four banks and the memory speed), four in
 * `kFloppySection` and two in `kOpticalSection` (whether each drive is
 * there), two in `kEthernetSection` and one in `kPrinterSection`. Everything
 * else in the file belongs to the installation and is not here.
 *
 * @param machine A settled machine.
 * @return Its settings.
 */
[[nodiscard]] Settings SettingsOf(const SettledMachine &machine);

/**
 * @brief Everything written into `previous.cfg` when a machine is started.
 *
 * `SettingsOf()`, with `bADB` after the other keys of `kSystemSection`, since
 * the Apple Desktop Bus came with the turbo board; then `kScreenSection`, the
 * one screen the window shows being the one the console is drawn on; then
 * `kBootSection`, with the ROM's Sound Out test off, since a sound server
 * that takes its samples late fails it. None of these makes the machine
 * another one, so a file is matched on `SettingsOf()` alone.
 *
 * @param machine A settled machine.
 * @return The settings, forty-five keys.
 */
[[nodiscard]] Settings WrittenFor(const SettledMachine &machine);

/** @brief What a machine is, in facts a person is told rather than keys. */
struct MachineDescription {
  MachineType kind = MachineType::kNextCube;  ///< `nMachineType` converted by `MachineTypeFrom()`; `MachineType::kNextCube` where none is written and `MachineType::kUnknown` for any other number.
  std::string_view model{};                   ///< `ModelName()` of the type; empty by default.
  std::string_view enclosure{};               ///< `EnclosureOf()` the type; empty by default.
  bool turbo = false;                         ///< Whether the turbo board is seated; `false` by default.
  bool colour = false;                        ///< Whether the color board is seated; `false` by default.
  bool nitro = false;                         ///< Whether it is a Nitro: a turbo board at `kNitroMhz`; `false` by default.
  bool dimension = false;                     ///< Whether any NeXTdimension board is seated; `false` by default.
  std::string_view cpu{};                     ///< The processor, such as `"68040"`; empty by default.
  std::int64_t mhz = kPlainMhz;               ///< `nCpuFreq`, `kPlainMhz` where none is written.
  std::int64_t memory_mb = 0;                 ///< The four banks added up in megabytes, held within 64 bits; `0` by default.
  Banks banks{};                              ///< The four banks in megabytes, `0` for each one not written; all `0` by default.
  std::string_view rtc{};                     ///< The clock chip, `"MCCS1850"` or `"MC68HC68T1"`; empty by default.
  std::string_view scsi{};                    ///< The SCSI chip, `"NCR53C90A"` or `"NCR53C90"`; empty by default.
  bool nbic = false;                          ///< Whether the NeXTbus interface chip is there; `false` by default.
};

/**
 * @brief What a machine is, from the keys that make it.
 *
 * Read the same from `SettingsOf()` and from a file, so the machine on the
 * shelf and the running one are described by one piece of arithmetic. A key
 * that is missing or no number reads as `configparser` and the Python admin
 * read it: the type as `MachineType::kNextCube`, the clock as `kPlainMhz`, the processor
 * level as `1`, a bank as `0`, a flag as false. A NeXTdimension is seated
 * where any `bEnabled` key of `kDimensionSection` is true.
 *
 * @param settings The settings, views of which the description holds none.
 * @return The description.
 */
[[nodiscard]] MachineDescription Describe(const Settings &settings);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_MACHINE_MACHINE_SETTINGS_HPP_
