/**
 * @file machine_settings.cpp
 * @brief A machine in `previous.cfg`'s keys, and the keys read back: see
 *        `machine_settings.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-machine/machine_settings.hpp"

#include "core/next/next_choices.hpp"
#include "core/text/any_case.hpp"
#include "core/text/trim.hpp"
#include "interface/admin-machine/machine_rules.hpp"

#include <algorithm>
#include <limits>
#include <span>

namespace prvsly::admin {

namespace {

/// The machine type: `MachineType::kNextComputer`, `MachineType::kNextCube` or `MachineType::kNextStation`.
constexpr std::string_view kMachineTypeKey = "nMachineType";
/// The processor's level: `kCpuLevel68030` or `kCpuLevel68040`.
constexpr std::string_view kCpuLevelKey = "nCpuLevel";
/// The clock in megahertz.
constexpr std::string_view kCpuFreqKey = "nCpuFreq";
/// The floating point unit: `kFpu68882` or `kFpuOnChip`.
constexpr std::string_view kFpuKey = "n_FPUType";
/// Whether the turbo board is seated.
constexpr std::string_view kTurboKey = "bTurbo";
/// Whether the color board is seated.
constexpr std::string_view kColorKey = "bColor";
/// The clock chip: true for the MCCS1850 of the turbo board, false for the MC68HC68T1.
constexpr std::string_view kRtcKey = "nRTC";
/// The SCSI chip: true for the 68040 machines' NCR53C90A, false for the NCR53C90.
constexpr std::string_view kScsiKey = "nSCSI";
/// Whether the NeXTbus interface chip is there, which the cubes have.
constexpr std::string_view kNbicKey = "bNBIC";
/// The DSP, as one of `kDspTypes`.
constexpr std::string_view kDspTypeKey = "nDSPType";
/// Whether the DSP has its memory expansion, `kDspMemoryExpanded`.
constexpr std::string_view kDspExpansionKey = "bDSPMemoryExpansion";
/// Whether the Apple Desktop Bus is used, which came with the turbo board.
constexpr std::string_view kAdbKey = "bADB";

/// The level Previous calls the 68030, the 1988 machine's: `"3"`.
constexpr std::string_view kCpuLevel68030 = "3";
/// The level Previous calls the 68040, every later machine's: `"4"`.
constexpr std::string_view kCpuLevel68040 = "4";
/// The separate floating point unit of the 1988 machine.
constexpr std::string_view kFpu68882 = "68882";
/// The unit on the 68040's chip, which Previous names after the processor.
constexpr std::string_view kFpuOnChip = "68040";
/// What `nDSPType` holds for each DSP, in `kDsps`' order: none `"0"`, plain
/// `"2"`, with its ROM `"1"`, as Previous's own enumeration reads none,
/// accurate, emulated.
constexpr std::array<std::string_view, kDsps.size()> kDspTypes{"0", "2", "1"};

/// What each board of `kDimensionSection` is seated by, in slot order.
constexpr std::array<std::string_view, kDimensionBoards> kDimensionEnabledKeys{"bEnabled0", "bEnabled1", "bEnabled2"};
/// What every board's seated key begins with, however many a file holds.
constexpr std::string_view kDimensionEnabledPrefix = "bEnabled";
/// Each board's four banks, in slot order.
constexpr std::array<std::array<std::string_view, kBanks>, kDimensionBoards> kDimensionBankKeys{{
    {"nMemoryBankSize00", "nMemoryBankSize01", "nMemoryBankSize02", "nMemoryBankSize03"},
    {"nMemoryBankSize10", "nMemoryBankSize11", "nMemoryBankSize12", "nMemoryBankSize13"},
    {"nMemoryBankSize20", "nMemoryBankSize21", "nMemoryBankSize22", "nMemoryBankSize23"},
}};
/// The slot the console is drawn from: `ConsoleSlot()`.
constexpr std::string_view kConsoleSlotKey = "nConsoleSlot";

/** @brief How one total of a NeXTdimension board's memory lies in its banks. */
struct DimensionLayout {
  std::int64_t megabytes = 0;  ///< The total; `0` by default, no board.
  Banks banks{};               ///< What each of its four banks holds; all `0` by default.
};

/// Each total `Settle()` leaves a board with, in its banks of 4 or 16 MB.
constexpr std::array<DimensionLayout, kDimensionMemory.size() + 1> kDimensionLayouts{{
    {.megabytes = 0, .banks = {0, 0, 0, 0}},
    {.megabytes = 4, .banks = {4, 0, 0, 0}},
    {.megabytes = 16, .banks = {16, 0, 0, 0}},
    {.megabytes = 32, .banks = {16, 16, 0, 0}},
    {.megabytes = 64, .banks = {16, 16, 16, 16}},
}};

/// The machine's four banks of `kMemorySection`, in order.
constexpr std::array<std::string_view, kBanks> kMemoryBankKeys{"nMemoryBankSize0", "nMemoryBankSize1", "nMemoryBankSize2", "nMemoryBankSize3"};
/// The memory's speed, a position Previous puts into a register and nothing else reads.
constexpr std::string_view kMemorySpeedKey = "nMemorySpeed";
/// The speed Previous starts every machine from and never moves: `1`.
constexpr std::int64_t kMemorySpeed = 1;

/// Whether each drive of `kFloppySection` or `kOpticalSection` is there, in order.
constexpr std::array<std::string_view, kFloppyDrivesInFile> kDriveKeys{"bDriveConnected0", "bDriveConnected1", "bDriveConnected2",
                                                                       "bDriveConnected3"};
/// The one drive of each kind a machine is given: the first.
constexpr std::size_t kFittedDrive = 0;

/// Whether the machine is on the network.
constexpr std::string_view kEthernetKey = "bEthernetConnected";
/// Whether it is on the twisted pair socket rather than thin wire.
constexpr std::string_view kTwistedPairKey = "bTwistedPair";
/// Whether the printer port is in use.
constexpr std::string_view kPrinterKey = "bPrinterConnected";

/// How Previous lays its screens out.
constexpr std::string_view kScreenModeKey = "nMode";
/// One screen in its one window: `0`, `SCREEN_SINGLE`.
constexpr std::int64_t kOneScreen = 0;
/// Which screen that window shows, numbered as `kConsoleSlotKey`.
constexpr std::string_view kSingleModeSlotKey = "nSingleModeSlot";
/// Whether the ROM runs its Sound Out power-on test.
constexpr std::string_view kSoundTestKey = "bEnableSoundTest";

/// The processor each level stands for, from level `0` to `5`, as Previous's
/// System overview names them.
constexpr std::array<std::string_view, 6> kCpuNames{"68000", "68010", "68020", "68030", "68040", "68060"};
/// The level read where a file writes none: `1`, as the Python admin reads it.
constexpr std::int64_t kCpuLevelWhereNoneIsWritten = 1;
/// The processor of a level nobody knows: the 68040.
constexpr std::string_view kUnknownCpu = "68040";
/// The clock chip of the turbo board.
constexpr std::string_view kRtcTurbo = "MCCS1850";
/// The clock chip of every other board.
constexpr std::string_view kRtcPlain = "MC68HC68T1";
/// The SCSI chip of the 68040 machines.
constexpr std::string_view kScsiLater = "NCR53C90A";
/// The SCSI chip of the 1988 machine.
constexpr std::string_view kScsiFirst = "NCR53C90";

/**
 * @brief The word Previous writes for a flag.
 * @param value The flag.
 * @return `kTrueWord` or `kFalseWord`.
 */
std::string Flag(bool value) { return std::string(value ? kTrueWord : kFalseWord); }

/**
 * @brief A number as the file holds it.
 * @param value Any number.
 * @return Its decimal digits, with a `-` before a negative one.
 */
std::string Number(std::int64_t value) { return std::to_string(value); }

/**
 * @brief The four banks a NeXTdimension board's total lies in.
 * @param megabytes A total `Settle()` leaves: `0` or one of `kDimensionMemory`.
 * @return Its banks; all `0` for a total that is none of them.
 */
Banks DimensionBanksOf(std::int64_t megabytes) {
  const auto found = std::ranges::find(kDimensionLayouts, megabytes, &DimensionLayout::megabytes);
  return found != kDimensionLayouts.end() ? found->banks : Banks{};
}

/**
 * @brief Two numbers added, held within 64 bits.
 * @param sum The sum so far.
 * @param more What is added.
 * @return The sum, or the largest or smallest 64-bit number where it would
 *         pass it.
 */
std::int64_t AddedWithin(std::int64_t sum, std::int64_t more) {
  constexpr std::int64_t kLargest = std::numeric_limits<std::int64_t>::max();
  constexpr std::int64_t kSmallest = std::numeric_limits<std::int64_t>::min();
  if (more > 0 && sum > kLargest - more) {
    return kLargest;
  }
  if (more < 0 && sum < kSmallest - more) {
    return kSmallest;
  }
  return sum + more;
}

/**
 * @brief Writes a machine's keys, those that make it and, for a start, the rest.
 * @param settings Where they go; changed.
 * @param machine The settled machine.
 * @param written `true` for `WrittenFor()`, `false` for `SettingsOf()`.
 */
void AddMachine(Settings &settings, const Machine &machine, bool written) {
  const bool first_machine = machine.kind == MachineType::kNextComputer;
  AddSetting(settings, kSystemSection, kMachineTypeKey, Number(MachineTypeNumber(machine.kind)));
  AddSetting(settings, kSystemSection, kCpuLevelKey, std::string(first_machine ? kCpuLevel68030 : kCpuLevel68040));
  AddSetting(settings, kSystemSection, kCpuFreqKey, Number(machine.mhz));
  AddSetting(settings, kSystemSection, kFpuKey, std::string(first_machine ? kFpu68882 : kFpuOnChip));
  AddSetting(settings, kSystemSection, kTurboKey, Flag(machine.turbo));
  AddSetting(settings, kSystemSection, kColorKey, Flag(machine.colour));
  AddSetting(settings, kSystemSection, kRtcKey, Flag(machine.turbo));
  AddSetting(settings, kSystemSection, kScsiKey, Flag(!first_machine));
  AddSetting(settings, kSystemSection, kNbicKey, Flag(machine.kind != MachineType::kNextStation));
  AddSetting(settings, kSystemSection, kDspTypeKey, std::string(kDspTypes.at(static_cast<std::size_t>(machine.dsp.value_or(Dsp::kPlain)))));
  AddSetting(settings, kSystemSection, kDspExpansionKey, Flag(machine.dsp_memory == kDspMemoryExpanded));
  if (written) {
    AddSetting(settings, kSystemSection, kAdbKey, Flag(machine.turbo));
  }
  for (std::size_t board = 0; board < kDimensionBoards; ++board) {
    const std::int64_t memory = machine.dimensions.at(board);
    AddSetting(settings, kDimensionSection, kDimensionEnabledKeys.at(board), Flag(memory != 0));
    const Banks banks = DimensionBanksOf(memory);
    for (std::size_t bank = 0; bank < kBanks; ++bank) {
      AddSetting(settings, kDimensionSection, kDimensionBankKeys.at(board).at(bank), Number(banks.at(bank)));
    }
  }
  AddSetting(settings, kDimensionSection, kConsoleSlotKey, Number(ConsoleSlot(machine.dimensions)));
  for (std::size_t bank = 0; bank < kBanks; ++bank) {
    AddSetting(settings, kMemorySection, kMemoryBankKeys.at(bank), Number(machine.banks.at(bank)));
  }
  AddSetting(settings, kMemorySection, kMemorySpeedKey, Number(kMemorySpeed));
  for (std::size_t drive = 0; drive < kFloppyDrivesInFile; ++drive) {
    AddSetting(settings, kFloppySection, kDriveKeys.at(drive), Flag(machine.floppy && drive == kFittedDrive));
  }
  for (std::size_t drive = 0; drive < next::kOpticalDrives; ++drive) {
    AddSetting(settings, kOpticalSection, kDriveKeys.at(drive), Flag(machine.optical && drive == kFittedDrive));
  }
  AddSetting(settings, kEthernetSection, kEthernetKey, Flag(machine.ethernet));
  AddSetting(settings, kEthernetSection, kTwistedPairKey, Flag(machine.ethernet && machine.socket == Socket::kTwistedPair));
  AddSetting(settings, kPrinterSection, kPrinterKey, Flag(machine.printer));
  if (written) {
    AddSetting(settings, kScreenSection, kScreenModeKey, Number(kOneScreen));
    AddSetting(settings, kScreenSection, kSingleModeSlotKey, Number(ConsoleSlot(machine.dimensions)));
    AddSetting(settings, kBootSection, kSoundTestKey, Flag(false));
  }
}

/**
 * @brief Whether any NeXTdimension board is seated, as `configparser` lists a
 *        section's keys: its own and those of `kDefaultSection`.
 * @param settings The settings.
 * @return `true` where any key beginning with `kDimensionEnabledPrefix` is a
 *         true flag.
 */
bool DimensionSeated(const Settings &settings) {
  if (!HoldsSection(settings, kDimensionSection)) {
    return false;
  }
  return std::ranges::any_of(settings.entries, [&](const Setting &setting) {
    const bool listed = setting.section == kDimensionSection || setting.section == kDefaultSection;
    return listed && setting.key.starts_with(kDimensionEnabledPrefix) && FlagOf(settings, kDimensionSection, setting.key);
  });
}

}  // namespace

bool FlagOf(const Settings &settings, std::string_view section, std::string_view key) {
  const std::optional<std::string_view> value = ValueOf(settings, section, key);
  return value && EqualAnyCase(TrimmedText(*value, kPythonBlanks), kTrueWord);
}

std::int64_t IntegerOf(const Settings &settings, std::string_view section, std::string_view key, std::int64_t fallback) {
  return WholeOr(ValueOf(settings, section, key), fallback);
}

Settings SettingsOf(const SettledMachine &machine) {
  Settings settings;
  AddMachine(settings, machine.Get(), false);
  return settings;
}

Settings WrittenFor(const SettledMachine &machine) {
  Settings settings;
  AddMachine(settings, machine.Get(), true);
  return settings;
}

MachineDescription Describe(const Settings &settings) {
  MachineDescription description;
  description.kind = MachineTypeFrom(IntegerOf(settings, kSystemSection, kMachineTypeKey, MachineTypeNumber(MachineType::kNextCube)));
  description.model = ModelName(description.kind);
  description.enclosure = EnclosureOf(description.kind);
  description.turbo = FlagOf(settings, kSystemSection, kTurboKey);
  description.colour = FlagOf(settings, kSystemSection, kColorKey);
  description.mhz = IntegerOf(settings, kSystemSection, kCpuFreqKey, kPlainMhz);
  description.nitro = description.turbo && description.mhz == kNitroMhz;
  description.dimension = DimensionSeated(settings);
  const std::int64_t level = IntegerOf(settings, kSystemSection, kCpuLevelKey, kCpuLevelWhereNoneIsWritten);
  const bool known_level = level >= 0 && level < static_cast<std::int64_t>(kCpuNames.size());
  description.cpu = known_level ? kCpuNames.at(static_cast<std::size_t>(level)) : kUnknownCpu;
  for (std::size_t bank = 0; bank < kBanks; ++bank) {
    description.banks.at(bank) = IntegerOf(settings, kMemorySection, kMemoryBankKeys.at(bank), 0);
    description.memory_mb = AddedWithin(description.memory_mb, description.banks.at(bank));
  }
  description.rtc = FlagOf(settings, kSystemSection, kRtcKey) ? kRtcTurbo : kRtcPlain;
  description.scsi = FlagOf(settings, kSystemSection, kScsiKey) ? kScsiLater : kScsiFirst;
  description.nbic = FlagOf(settings, kSystemSection, kNbicKey);
  return description;
}

}  // namespace prvsly::admin
