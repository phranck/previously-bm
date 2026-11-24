//
// machine_settings_test.cpp
//
// Tests what a machine is in previous.cfg's keys and what such keys say about
// it (interface/admin-machine/machine_settings.hpp). The cases are those of
// the Python admin's tests/test_machines.py about settings_for() and
// written_for(), and of tests/test_config.py about describe() that need no
// file.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/admin-machine/machine_settings.hpp"
#include "core/testing/check.hpp"

#include <algorithm>
#include <cctype>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using prvsly::admin::Machine;
using prvsly::Settings;
using prvsly::test::Check;
namespace admin = prvsly::admin;

constexpr const char *kName = "machine settings";

/// The settings of a catalogue machine.
Settings Of(std::string_view identifier) { return admin::SettingsOf(admin::Settle(admin::FindMachine(identifier)->machine)); }

/// The settings of a machine somebody put together, settled.
Settings Of(const Machine &machine) { return admin::SettingsOf(admin::Settle(machine)); }

/// A plain NeXTcube with four banks of 16 MB, as the Python tests' `drafted()`.
Machine Cube() { return Machine{.banks = {16, 16, 16, 16}}; }

/// A value, or `"<none>"`.
std::string Value(const Settings &settings, std::string_view section, std::string_view key) {
  const auto value = prvsly::ValueOf(settings, section, key);
  return value ? std::string(*value) : std::string("<none>");
}

/// The keys of one section, with their values, in order.
std::vector<std::pair<std::string, std::string>> Section(const Settings &settings, std::string_view section) {
  std::vector<std::pair<std::string, std::string>> keys;
  for (const prvsly::Setting &setting : settings.entries) {
    if (setting.section == section) {
      keys.emplace_back(setting.key, setting.value);
    }
  }
  return keys;
}

/// Every setting as one line, `section key value`, in order, but those of one key.
std::vector<std::string> Lines(const Settings &settings, std::string_view without = {}) {
  std::vector<std::string> lines;
  for (const prvsly::Setting &setting : settings.entries) {
    if (setting.key != without) {
      lines.push_back(std::string(setting.section) + " " + std::string(setting.key) + " " + setting.value);
    }
  }
  return lines;
}

void TestShape() {
  std::set<std::vector<std::string>> shapes;
  for (const admin::CatalogueMachine &entry : admin::kCatalogue) {
    std::vector<std::string> shape;
    for (const prvsly::Setting &setting : Of(entry.identifier).entries) {
      shape.push_back(std::string(setting.section) + "/" + std::string(setting.key));
    }
    shapes.insert(shape);
  }
  Check(shapes.size() == 1 && shapes.begin()->size() == 41, kName, "every machine sets the same 41 keys");
  const Settings settings = Of("nextcube");
  Check(settings.sections == std::vector<std::string_view>{"System", "Dimension", "Memory", "Floppy", "MagnetoOptical", "Ethernet", "Printer"},
        kName, "the sections stand in the order the Python admin writes them");
  bool memory = true;
  for (const admin::CatalogueMachine &entry : admin::kCatalogue) {
    const auto keys = Section(Of(entry.identifier), prvsly::kMemorySection);
    memory = memory && keys.size() == 5 && keys.back() == std::pair<std::string, std::string>{"nMemorySpeed", "1"} &&
             std::ranges::all_of(keys, [](const auto &key) { return !key.second.empty() && std::ranges::all_of(key.second, ::isdigit); });
  }
  Check(memory, kName, "memory is four banks of whole megabytes and the speed Previous starts from");
}

void TestSystem() {
  const Settings computer = Of("next-computer");
  Check(Value(computer, "System", "nCpuLevel") == "3" && Value(computer, "System", "n_FPUType") == "68882" &&
            Value(computer, "System", "nSCSI") == "FALSE" && Value(computer, "System", "bTurbo") == "FALSE",
        kName, "the 1988 machine is a 68030 with a separate 68882, the older SCSI chip, and no turbo board");
  bool later = true;
  bool clock_chip = true;
  bool bus_chip = true;
  bool clock = true;
  bool colour = true;
  for (const admin::CatalogueMachine &entry : admin::kCatalogue) {
    const Settings settings = Of(entry.identifier);
    if (entry.identifier != "next-computer") {
      later = later && Value(settings, "System", "nCpuLevel") == "4" && Value(settings, "System", "n_FPUType") == "68040" &&
              Value(settings, "System", "nSCSI") == "TRUE";
    }
    clock_chip = clock_chip && Value(settings, "System", "nRTC") == (entry.machine.turbo ? "TRUE" : "FALSE");
    bus_chip = bus_chip && Value(settings, "System", "bNBIC") == (entry.machine.kind == admin::MachineType::kNextStation ? "FALSE" : "TRUE");
    const std::string wanted = entry.machine.mhz == admin::kNitroMhz ? "40" : entry.machine.turbo ? "33" : "25";
    clock = clock && Value(settings, "System", "nCpuFreq") == wanted && (entry.machine.mhz != admin::kNitroMhz || entry.machine.turbo);
    colour = colour && (Value(settings, "System", "bColor") != "TRUE" || entry.machine.kind == admin::MachineType::kNextStation);
  }
  Check(later, kName, "everything after it is a 68040 with the unit on the chip");
  Check(clock_chip && Value(Of("nextstation-color"), "System", "nRTC") == "FALSE", kName,
        "only a turbo board carries the later clock chip, the color station the plain board's");
  Check(bus_chip, kName, "the bus chip is in the cubes and not in the station");
  Check(clock, kName, "the clock follows the board rather than the machine");
  Check(colour, kName, "only the station carries color of its own");
  Check(Value(Of("nextcube-turbo"), "System", "nCpuFreq") == "33" && Value(Of("nextcube-turbo-nitro"), "System", "nCpuFreq") == "40" &&
            Lines(Of("nextcube-turbo"), "nCpuFreq") == Lines(Of("nextcube-turbo-nitro"), "nCpuFreq"),
        kName, "a Nitro is a faster clock and nothing else");
}

void TestDsp() {
  const auto type = [](admin::Dsp dsp) {
    Machine machine = Cube();
    machine.dsp = dsp;
    return Value(Of(machine), "System", "nDSPType");
  };
  Check(type(admin::Dsp::kNone) == "0" && type(admin::Dsp::kWithRom) == "1" && type(admin::Dsp::kPlain) == "2", kName,
        "what Previous is told about the DSP, the chip with its ROM in the middle");
  const auto expansion = [](std::int64_t memory) {
    Machine machine = Cube();
    machine.dsp_memory = memory;
    return Value(Of(machine), "System", "bDSPMemoryExpansion");
  };
  Check(expansion(admin::kDspMemoryExpanded) == "TRUE" && expansion(admin::kDspMemoryPlain) == "FALSE", kName,
        "the DSP's memory is written as the flag Previous holds");
}

void TestDimension() {
  const Settings with_board = Of("nextcube-dimension");
  const Settings without = Of("nextcube");
  Check(Value(with_board, "Dimension", "bEnabled0") == "TRUE" && Value(with_board, "Dimension", "bEnabled1") == "FALSE" &&
            Value(with_board, "Dimension", "bEnabled2") == "FALSE" && Value(with_board, "Dimension", "nConsoleSlot") == "2",
        kName, "a seated board answers from its own slot, an absent one from none");
  Check(Value(with_board, "Dimension", "nMemoryBankSize00") == "16" && Value(with_board, "Dimension", "nMemoryBankSize01") == "16" &&
            Value(with_board, "Dimension", "nMemoryBankSize02") == "0",
        kName, "the catalogue's 32 MB board is two banks of 16");
  Check(Value(without, "Dimension", "bEnabled0") == "FALSE" && Value(without, "Dimension", "nConsoleSlot") == "0" &&
            Value(without, "Dimension", "nMemoryBankSize00") == "0",
        kName, "a cube without a board writes every slot empty");
  Machine three = Cube();
  three.dimensions = {4, 16, 64};
  const Settings boards = Of(three);
  Check(Value(boards, "Dimension", "bEnabled1") == "TRUE" && Value(boards, "Dimension", "bEnabled2") == "TRUE" &&
            Value(boards, "Dimension", "nMemoryBankSize00") == "4" && Value(boards, "Dimension", "nMemoryBankSize10") == "16" &&
            Value(boards, "Dimension", "nMemoryBankSize23") == "16",
        kName, "each board's total is laid out in its four banks");
}

void TestDrivesNetworkPrinter() {
  const auto drives = [](bool floppy, bool optical) {
    Machine machine = Cube();
    machine.floppy = floppy;
    machine.optical = optical;
    return Of(machine);
  };
  const Settings floppy = drives(true, false);
  Check(Section(floppy, "Floppy") == std::vector<std::pair<std::string, std::string>>{{"bDriveConnected0", "TRUE"},
                                                                                       {"bDriveConnected1", "FALSE"},
                                                                                       {"bDriveConnected2", "FALSE"},
                                                                                       {"bDriveConnected3", "FALSE"}} &&
            Section(floppy, "MagnetoOptical") ==
                std::vector<std::pair<std::string, std::string>>{{"bDriveConnected0", "FALSE"}, {"bDriveConnected1", "FALSE"}} &&
            Value(drives(false, true), "MagnetoOptical", "bDriveConnected0") == "TRUE",
        kName, "one drive of each kind is written, and the rest are absent");
  const auto ethernet = [](bool connected, admin::Socket socket) {
    Machine machine = Cube();
    machine.ethernet = connected;
    machine.socket = socket;
    return Section(Of(machine), "Ethernet");
  };
  using Keys = std::vector<std::pair<std::string, std::string>>;
  Check(ethernet(true, admin::Socket::kThinWire) == Keys{{"bEthernetConnected", "TRUE"}, {"bTwistedPair", "FALSE"}} &&
            ethernet(true, admin::Socket::kTwistedPair).back().second == "TRUE" &&
            ethernet(false, admin::Socket::kTwistedPair) == Keys{{"bEthernetConnected", "FALSE"}, {"bTwistedPair", "FALSE"}},
        kName, "the socket is written as the flag Previous holds, and a machine off the network is on neither");
  Machine printer = Cube();
  printer.printer = true;
  Check(Value(Of(printer), "Printer", "bPrinterConnected") == "TRUE" && Value(Of(Cube()), "Printer", "bPrinterConnected") == "FALSE", kName,
        "the printer port is written");
}

void TestWritten() {
  const admin::SettledMachine with_board = admin::Settle(admin::FindMachine("nextcube-turbo-dimension")->machine);
  const admin::SettledMachine without = admin::Settle(admin::FindMachine("nextcube-turbo")->machine);
  using Keys = std::vector<std::pair<std::string, std::string>>;
  Check(Section(admin::WrittenFor(with_board), "Screen") == Keys{{"nMode", "0"}, {"nSingleModeSlot", "2"}} &&
            Section(admin::WrittenFor(without), "Screen") == Keys{{"nMode", "0"}, {"nSingleModeSlot", "0"}},
        kName, "the window shows the screen the console is on");
  std::vector<std::string> rest = Lines(admin::WrittenFor(with_board), "bADB");
  std::erase_if(rest, [](const std::string &line) { return line.starts_with("Screen ") || line.starts_with("Boot "); });
  Check(rest == Lines(admin::SettingsOf(with_board)), kName, "everything else written is what the machine is");
  bool sound = true;
  bool bus = true;
  for (const admin::CatalogueMachine &entry : admin::kCatalogue) {
    const Settings written = admin::WrittenFor(admin::Settle(entry.machine));
    sound = sound && Section(written, "Boot") == Keys{{"bEnableSoundTest", "FALSE"}};
    const auto system = Section(written, "System");
    bus = bus && system.back() == std::pair<std::string, std::string>{"bADB", entry.machine.turbo ? "TRUE" : "FALSE"} && system.size() == 12;
  }
  Check(sound, kName, "every machine starts without the Sound Out test");
  Check(bus, kName, "a turbo board brings the desktop bus, written after the other System keys");
  Check(admin::WrittenFor(with_board).sections.back() == "Boot" && admin::WrittenFor(with_board).entries.size() == 45, kName,
        "forty-five keys are written, the Boot section last");
}

void TestLookups() {
  Settings settings;
  prvsly::AddSetting(settings, "System", "nMachineType", "2");
  prvsly::AddSetting(settings, "DEFAULT", "bTurbo", " true ");
  prvsly::AddSetting(settings, "Memory", "nMemoryBankSize0", "x");
  settings.sections.emplace_back("Empty");
  Check(prvsly::HoldsSection(settings, "Empty") && !prvsly::HoldsSection(settings, "Screen") && !prvsly::HoldsSection(settings, "system"),
        kName, "a section with no key is a section, and names are compared as they are written");
  Check(prvsly::ValueOf(settings, "System", "nMachineType") == "2" && !prvsly::ValueOf(settings, "System", "nmachinetype"), kName,
        "a key is found case and all");
  Check(prvsly::ValueOf(settings, "System", "bTurbo") == " true " && prvsly::ValueOf(settings, "Empty", "bTurbo") == " true " &&
            !prvsly::ValueOf(settings, "Screen", "bTurbo"),
        kName, "a key a section lacks comes from DEFAULT, but only for a section that is there");
  Check(admin::FlagOf(settings, "System", "bTurbo") && !admin::FlagOf(settings, "System", "nMachineType") &&
            !admin::FlagOf(settings, "System", "bColor"),
        kName, "a flag is TRUE in any case with blanks around it, and false otherwise");
  Check(admin::IntegerOf(settings, "System", "nMachineType", 1) == 2 && admin::IntegerOf(settings, "Memory", "nMemoryBankSize0", 7) == 7 &&
            admin::IntegerOf(settings, "Memory", "nMemoryBankSize1", 9) == 9,
        kName, "a number reads, and no number or none answers the fallback");
}

void TestDescribe() {
  const admin::MachineDescription station = admin::Describe(Of("nextstation-turbo-color"));
  Check(station.kind == admin::MachineType::kNextStation && station.model == "NeXTstation" && station.enclosure == "station" && station.turbo &&
            station.colour && !station.nitro && !station.dimension && station.cpu == "68040" && station.mhz == 33 &&
            station.memory_mb == 128 && station.banks == admin::Banks{32, 32, 32, 32} && station.rtc == "MCCS1850" &&
            station.scsi == "NCR53C90A" && !station.nbic,
        kName, "a catalogue machine is described in facts");
  bool nitro = true;
  for (const auto &[identifier, wanted] : std::vector<std::pair<std::string_view, bool>>{
           {"nextcube-turbo-nitro", true}, {"nextstation-turbo-color-nitro", true}, {"nextcube-turbo", false}, {"nextstation-turbo-color", false}}) {
    nitro = nitro && admin::Describe(Of(identifier)).nitro == wanted;
  }
  Check(nitro, kName, "a Nitro travels as a fact");
  Check(admin::Describe(Of("nextcube-dimension")).dimension && admin::Describe(Of("next-computer")).cpu == "68030", kName,
        "a seated board and the 1988 machine's processor are facts");
  Settings level;
  prvsly::AddSetting(level, "System", "nCpuLevel", "3");
  const admin::MachineDescription sparse = admin::Describe(level);
  Check(sparse.cpu == "68030" && sparse.kind == admin::MachineType::kNextCube && sparse.model == "NeXTcube" && sparse.mhz == 25 &&
            sparse.memory_mb == 0 && sparse.rtc == "MC68HC68T1" && sparse.scsi == "NCR53C90" && !sparse.nbic,
        kName, "the processor is the one the level stands for, and what is not written reads as the Python admin reads it");
  Settings odd;
  prvsly::AddSetting(odd, "System", "nMachineType", "7");
  prvsly::AddSetting(odd, "System", "nCpuLevel", "9");
  prvsly::AddSetting(odd, "Memory", "nMemoryBankSize0", "9223372036854775807");
  prvsly::AddSetting(odd, "Memory", "nMemoryBankSize1", "1");
  const admin::MachineDescription unknown = admin::Describe(odd);
  Check(unknown.kind == admin::MachineType::kUnknown && unknown.model == "?" && unknown.enclosure == "cube" && unknown.cpu == "68040" &&
            unknown.memory_mb == INT64_MAX,
        kName, "an unknown type and level have a model and a processor, and a sum past 64 bits stops at the largest");
  Settings negative;
  prvsly::AddSetting(negative, "System", "nMachineType", "-9");
  const admin::MachineDescription negative_type = admin::Describe(negative);
  Check(negative_type.kind == admin::MachineType::kUnknown && negative_type.model == "?" && negative_type.enclosure == "cube", kName,
        "a negative machine type stays unknown and keeps the cube fallback");
  Check(admin::Describe(Of("next-computer")).kind == admin::MachineType::kNextComputer &&
            admin::Describe(Of("nextcube")).kind == admin::MachineType::kNextCube &&
            admin::Describe(Of("nextstation")).kind == admin::MachineType::kNextStation,
        kName, "all three machine types survive their configuration round trip");
  Machine unknown_output = Cube();
  unknown_output.kind = admin::MachineType::kUnknown;
  Check(Value(Of(unknown_output), "System", "nMachineType") == "-1", kName, "an unknown machine type has an explicit configuration representation");
  Check(admin::Describe(Settings{}).cpu == "68010", kName, "a file with no level reads level 1, as the Python admin does");
  Settings mixed;
  prvsly::AddSetting(mixed, "System", "bTurbo", "TRUE");
  prvsly::AddSetting(mixed, "System", "nRTC", "FALSE");
  prvsly::AddSetting(mixed, "System", "bColor", "FALSE");
  prvsly::AddSetting(mixed, "Memory", "nMemoryBankSize0", "16");
  prvsly::AddSetting(mixed, "Memory", "nMemoryBankSize1", "4");
  prvsly::AddSetting(mixed, "Memory", "nMemoryBankSize3", "1");
  const admin::MachineDescription chips = admin::Describe(mixed);
  Check(chips.turbo && chips.rtc == "MC68HC68T1" && !chips.colour && chips.banks == admin::Banks{16, 4, 0, 1} && chips.memory_mb == 21,
        kName, "each chip, each board and each bank is read from its own key");
  Settings fast;
  prvsly::AddSetting(fast, "System", "bTurbo", "FALSE");
  prvsly::AddSetting(fast, "System", "nCpuFreq", "40");
  Check(!admin::Describe(fast).nitro && admin::Describe(fast).mhz == 40, kName, "a fast clock without a turbo board is no Nitro");
}

}  // namespace

int main() {
  TestShape();
  TestSystem();
  TestDsp();
  TestDimension();
  TestDrivesNetworkPrinter();
  TestWritten();
  TestLookups();
  TestDescribe();
  return prvsly::test::Finish();
}
