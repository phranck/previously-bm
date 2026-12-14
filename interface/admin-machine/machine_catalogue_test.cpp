//
// machine_catalogue_test.cpp
//
// Tests the machines the admin offers and the rules that hold a machine to
// what Previous would run (interface/admin-machine/machine_catalogue.hpp):
// the catalogue, Settle(), the banks, the totals, the clocks, and how a text
// is read as a number. The cases are those of the Python admin's
// tests/test_machines.py that are about these.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/admin-machine/machine_catalogue.hpp"
#include "interface/admin-machine/machine_rules.hpp"
#include "core/next/next_choices.hpp"
#include "core/testing/check.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <set>
#include <span>
#include <string_view>
#include <vector>

namespace {

using prvsly::admin::Banks;
using prvsly::admin::Dsp;
using prvsly::admin::Machine;
using prvsly::admin::Settle;
using prvsly::admin::Socket;
using prvsly::test::Check;
namespace admin = prvsly::admin;

constexpr const char *kName = "machine catalogue";

/// A plain NeXTcube at 25 MHz with four banks of 16 MB, as the Python tests'
/// `drafted()` starts every machine they put together.
Machine Cube() { return Machine{.banks = {16, 16, 16, 16}}; }

/// The settled fields of a machine.
Machine Settled(const Machine &machine) { return Settle(machine).Get(); }

/// Whether a view holds exactly these numbers.
bool Holds(std::span<const std::int64_t> view, std::initializer_list<std::int64_t> numbers) {
  return std::ranges::equal(view, numbers);
}

void TestCatalogue() {
  std::set<std::string_view> identifiers;
  for (const admin::CatalogueMachine &entry : admin::kCatalogue) {
    identifiers.insert(entry.identifier);
  }
  Check(identifiers.size() == admin::kCatalogue.size() && admin::kCatalogue.size() == 11, kName,
        "eleven machines, every identifier used once");
  const admin::CatalogueMachine *turbo = admin::FindMachine("nextcube-turbo");
  Check(turbo != nullptr && turbo->name == "NeXTcube Turbo", kName, "a machine is found by its identifier");
  Check(admin::FindMachine("amiga-2000") == nullptr && admin::FindMachine("") == nullptr && admin::FindMachine("NeXTcube Turbo") == nullptr,
        kName, "something that is not a machine's identifier finds none, a name neither");
  bool settled = true;
  bool cases = true;
  bool boards_on_cubes = true;
  bool network = true;
  bool dsps = true;
  for (const admin::CatalogueMachine &entry : admin::kCatalogue) {
    const Machine &machine = entry.machine;
    settled = settled && Settled(machine) == machine;
    cases = cases && machine.kind != admin::MachineType::kUnknown;
    boards_on_cubes = boards_on_cubes && (machine.dimensions == admin::kNoBoards || machine.kind == admin::MachineType::kNextCube);
    network = network && machine.ethernet && machine.socket == Socket::kThinWire && !machine.printer;
    const std::int64_t memory = machine.kind == admin::MachineType::kNextComputer ? admin::kDspMemoryPlain : admin::kDspMemoryExpanded;
    dsps = dsps && machine.dsp == Dsp::kPlain && machine.dsp_memory == memory;
  }
  Check(settled, kName, "the eleven are already what Previous would make of them");
  Check(cases, kName, "every machine is a type whose case the interface knows");
  Check(boards_on_cubes, kName, "only a cube carries a NeXTdimension");
  Check(network, kName, "every machine is on the network on thin wire and has no printer");
  Check(dsps, kName, "every machine has the plain DSP, and only the 1988 machine one without the expansion");
  const Machine &computer = admin::FindMachine("next-computer")->machine;
  Check(!computer.turbo && !computer.floppy && computer.optical, kName,
        "the 1988 machine has no turbo board, the optical drive and no floppy");
}

void TestCasesAndNames() {
  Check(admin::EnclosureOf(admin::MachineType::kNextComputer) == "cube" && admin::EnclosureOf(admin::MachineType::kNextCube) == "cube" &&
            admin::EnclosureOf(admin::MachineType::kNextStation) == "station",
        kName, "the 1988 machine and the cube stand in the cube's case, the station in its own");
  Check(admin::EnclosureOf(admin::MachineType::kUnknown) == "cube", kName, "a machine type nobody knows still has a case");
  Check(admin::ModelName(admin::MachineType::kNextComputer) == "NeXT Computer" &&
            admin::ModelName(admin::MachineType::kNextCube) == "NeXTcube" && admin::ModelName(admin::MachineType::kNextStation) == "NeXTstation" &&
            admin::ModelName(admin::MachineType::kUnknown) == "?",
        kName, "each type has the model's own name, and one nobody knows is \"?\"");
  Check(admin::DspName(Dsp::kNone) == "none" && admin::DspName(Dsp::kPlain) == "plain" && admin::DspName(Dsp::kWithRom) == "with-rom",
        kName, "the DSPs' names");
  bool named = true;
  for (const Dsp dsp : admin::kDsps) {
    named = named && admin::DspNamed(admin::DspName(dsp)) == dsp;
  }
  Check(named && !admin::DspNamed("grosser Chip") && !admin::DspNamed("Plain") && !admin::DspNamed(""), kName,
        "a DSP is found by its name and by nothing else");
  Check(admin::SocketName(Socket::kThinWire) == "thin-wire" && admin::SocketName(Socket::kTwistedPair) == "twisted-pair" &&
            admin::SocketNamed("twisted-pair") == Socket::kTwistedPair && !admin::SocketNamed("coax"),
        kName, "the sockets' names, and a socket found by its name only");
}

void TestMachineTypeConversions() {
  using admin::MachineType;
  Check(admin::MachineTypeFrom(0) == MachineType::kNextComputer && admin::MachineTypeFrom(1) == MachineType::kNextCube &&
            admin::MachineTypeFrom(2) == MachineType::kNextStation,
        kName, "Previous's three machine numbers convert to their semantic types");
  Check(admin::MachineTypeFrom(-1) == MachineType::kUnknown && admin::MachineTypeFrom(3) == MachineType::kUnknown &&
            admin::MachineTypeFrom(INT64_MIN) == MachineType::kUnknown && admin::MachineTypeFrom(INT64_MAX) == MachineType::kUnknown,
        kName, "negative and unknown machine numbers never become a valid machine");
  Check(admin::MachineTypeNumber(MachineType::kNextComputer) == 0 && admin::MachineTypeNumber(MachineType::kNextCube) == 1 &&
            admin::MachineTypeNumber(MachineType::kNextStation) == 2 && admin::MachineTypeNumber(MachineType::kUnknown) == -1,
        kName, "machine types serialize explicitly, with unknown outside Previous's domain");
}

void TestNumbersFromText() {
  Check(admin::ReadWhole("7") == 7 && admin::ReadWhole(" 7 ") == 7 && admin::ReadWhole("\t-12\n") == -12 && admin::ReadWhole("+3") == 3,
        kName, "a whole number reads with blanks around it and a sign before it");
  Check(!admin::ReadWhole("") && !admin::ReadWhole("  ") && !admin::ReadWhole(std::nullopt) && !admin::ReadWhole("sixteen") &&
            !admin::ReadWhole("1.5") && !admin::ReadWhole("+-1") && !admin::ReadWhole("- 1") && !admin::ReadWhole("0x10"),
        kName, "nothing, a word, a fraction, two signs, a sign apart and hexadecimal read as no number");
  Check(admin::ReadWhole("9223372036854775807") == INT64_MAX && !admin::ReadWhole("9223372036854775808"), kName,
        "a number past 64 bits reads as none");
  Check(admin::WholeOr("sixteen", 4) == 4 && admin::WholeOr(std::nullopt, 1) == 1 && admin::WholeOr("2", 1) == 2, kName,
        "what is no number answers the fallback");
}

void TestColourTurboAndBoards() {
  bool cubes_lose_colour = true;
  for (const admin::MachineType kind : {admin::MachineType::kNextComputer, admin::MachineType::kNextCube}) {
    Machine machine = Cube();
    machine.kind = kind;
    machine.colour = true;
    cubes_lose_colour = cubes_lose_colour && !Settled(machine).colour;
  }
  Check(cubes_lose_colour, kName, "a cube cannot have color");
  Machine station = Cube();
  station.kind = admin::MachineType::kNextStation;
  station.colour = true;
  Check(Settled(station).colour, kName, "only a station keeps color");
  Machine computer = Cube();
  computer.kind = admin::MachineType::kNextComputer;
  computer.turbo = true;
  Check(!Settled(computer).turbo, kName, "the 1988 machine cannot have a turbo board");
  Machine boarded = Cube();
  boarded.kind = admin::MachineType::kNextStation;
  boarded.dimensions = admin::kOneBoard;
  Check(Settled(boarded).dimensions == admin::kNoBoards, kName, "a station cannot hold a NeXTdimension");
  bool both_cubes = true;
  for (const admin::MachineType kind : {admin::MachineType::kNextComputer, admin::MachineType::kNextCube}) {
    Machine cube = Cube();
    cube.kind = kind;
    cube.dimensions = admin::kOneBoard;
    both_cubes = both_cubes && Settled(cube).dimensions == admin::kOneBoard;
  }
  Check(both_cubes, kName, "both cubes take a NeXTdimension");
  const auto board = [](std::int64_t memory) {
    Machine cube = Cube();
    cube.dimensions = {memory, 0, 0};
    return Settled(cube).dimensions;
  };
  Check(board(64) == admin::Dimensions{64, 0, 0} && board(20) == admin::Dimensions{16, 0, 0} && board(3) == admin::kNoBoards &&
            board(999) == admin::Dimensions{64, 0, 0} && board(-5) == admin::kNoBoards,
        kName, "a board takes the largest size it can have that is no bigger, and below the smallest is no board");
}

void TestClocks() {
  const auto clock = [](bool turbo, std::int64_t mhz) {
    Machine machine = Cube();
    machine.turbo = turbo;
    machine.mhz = mhz;
    return Settled(machine).mhz;
  };
  Check(clock(true, admin::kNitroMhz) == admin::kNitroMhz, kName, "a turbo board at a Nitro's clock stays a Nitro");
  bool steps = true;
  for (const prvsly::next::CpuClock &step : std::span{prvsly::next::kCpuClocks}.subspan(1)) {
    steps = steps && clock(false, step.megahertz) == step.megahertz && clock(true, step.megahertz) == step.megahertz;
  }
  Check(steps, kName, "each faster step of the Cockpit's CPU clock stays, 40 MHz included, with a turbo board or without");
  Check(clock(true, 0) == admin::kTurboMhz && clock(false, 0) == admin::kPlainMhz && clock(false, 99) == admin::kPlainMhz, kName,
        "a clock the machine cannot have becomes the one its boards give it");
  bool kept = true;
  for (const std::int64_t mhz : {16, 20, 25, 33}) {
    kept = kept && clock(false, mhz) == mhz && clock(true, mhz) == mhz;
  }
  Check(kept, kName, "the four slower clocks survive a change of board");
  Check(Holds(admin::ClocksFor(0), {16, 20, 25, 33}) && Holds(admin::ClocksFor(1799), {16, 20, 25, 33}) &&
            Holds(admin::ClocksFor(1800), {16, 20, 25, 33, 40}) && Holds(admin::ClocksFor(2399), {16, 20, 25, 33, 40}) &&
            Holds(admin::ClocksFor(2400), {16, 20, 25, 33, 40, 50, 60, 80}),
        kName, "the editor adds the Cockpit steps at the same ARM thresholds");
}

void TestBanks() {
  const auto banks = [](admin::MachineType kind, bool turbo, bool colour, Banks asked) {
    Machine machine = Cube();
    machine.kind = kind;
    machine.turbo = turbo;
    machine.colour = colour;
    machine.banks = asked;
    return Settled(machine).banks;
  };
  Check(banks(admin::MachineType::kNextCube, true, false, {1, 3, 9, 64}) == Banks{8, 8, 32, 32} &&
            banks(admin::MachineType::kNextCube, false, false, {1, 2, 5, 64}) == Banks{4, 4, 16, 16} &&
            banks(admin::MachineType::kNextStation, false, true, {1, 3, 9, 64}) == Banks{8, 8, 8, 8},
        kName, "a bank is rounded up to a size the machine has and capped at the largest");
  Check(banks(admin::MachineType::kNextCube, false, false, {16, 0, 0, 0}) == Banks{16, 0, 0, 0}, kName, "an empty bank stays empty");
  Check(banks(admin::MachineType::kNextStation, false, false, {16, 16, 16, 16}) == Banks{16, 16, 0, 0}, kName,
        "a plain station reaches two banks only");
  Check(banks(admin::MachineType::kNextStation, false, true, {8, 8, 8, 8}) == Banks{8, 8, 8, 8} &&
            banks(admin::MachineType::kNextStation, true, false, {32, 32, 32, 32}) == Banks{32, 32, 32, 32},
        kName, "color and a turbo board give a station all four banks");
  Check(banks(admin::MachineType::kNextCube, false, false, {admin::WholeOr("", 0), admin::WholeOr(std::nullopt, 0), admin::WholeOr("sixteen", 0), 16}) ==
            Banks{4, 0, 0, 16},
        kName, "a bank that is no number is an empty one, and the first then the least it boots from");
  Check(banks(admin::MachineType::kNextCube, false, false, {0, 16, 0, 0}) == Banks{4, 16, 0, 0} &&
            banks(admin::MachineType::kNextCube, true, false, {0, 32, 0, 0}) == Banks{8, 32, 0, 0} &&
            banks(admin::MachineType::kNextCube, false, false, {-8, 0, 0, 0}) == Banks{4, 0, 0, 0},
        kName, "emptying the first bank leaves the least it can boot from");
  Check(banks(admin::MachineType::kNextCube, false, false, {16, 0, 16, 0}) == Banks{16, 0, 16, 0}, kName, "a gap behind the first bank is left alone");
}

void TestRowsOfSizes() {
  const std::array<std::int64_t, 1> one{16};
  const std::array<std::int64_t, 5> five{16, 16, 16, 16, 8};
  Check(admin::BanksFrom(one) == Banks{16, 0, 0, 0} && admin::BanksFrom(five) == Banks{16, 16, 16, 16} && admin::BanksFrom({}) == Banks{},
        kName, "a row with the wrong number of banks gets four, the missing empty and the fifth gone");
  Check(admin::DimensionsFrom(one) == admin::Dimensions{16, 0, 0} && admin::DimensionsFrom(five) == admin::Dimensions{16, 16, 16}, kName,
        "a row with the wrong number of boards gets three");
}

void TestBankSizes() {
  const auto station = admin::BankSizes(admin::MachineType::kNextStation, false, false);
  Check(Holds(station[1], {0, 1, 4, 16}) && Holds(station[2], {0}) && Holds(station[3], {0}) && station.size() == admin::kBanks,
        kName, "a bank a plain station cannot reach offers nothing but zero");
  Check(Holds(admin::BankSizes(admin::MachineType::kNextCube, true, false)[1], {0, 2, 8, 32}) &&
            Holds(admin::BankSizes(admin::MachineType::kNextStation, false, true)[1], {0, 2, 8}) &&
            Holds(admin::BankSizes(admin::MachineType::kNextCube, false, false)[1], {0, 1, 4, 16}),
        kName, "what each kind of machine offers a bank");
  Check(Holds(admin::BankSizes(admin::MachineType::kNextStation, true, true)[1], {0, 2, 8, 32}), kName,
        "a turbo board decides the sizes before color does");
  Check(Holds(admin::BankSizes(admin::MachineType::kNextStation, true, false)[admin::kFirstBank], {8, 32}) &&
            Holds(admin::BankSizes(admin::MachineType::kNextStation, false, true)[admin::kFirstBank], {8}) &&
            Holds(admin::BankSizes(admin::MachineType::kNextStation, false, false)[admin::kFirstBank], {4, 16}),
        kName, "the first bank offers nothing it cannot boot from, and no empty socket");
}

/// The totals a machine is offered, in megabytes.
std::vector<std::int64_t> Totals(admin::MachineType kind, bool turbo, bool colour) {
  std::vector<std::int64_t> totals;
  const admin::MemoryTotals offered = admin::MemoryTotalsOf(kind, turbo, colour);
  for (const admin::MemoryTotal &total : offered.Offered()) {
    totals.push_back(total.megabytes);
  }
  return totals;
}

void TestTotals() {
  bool shipped = true;
  for (const admin::CatalogueMachine &entry : admin::kCatalogue) {
    const Machine &machine = entry.machine;
    std::int64_t total = 0;
    for (const std::int64_t bank : machine.banks) {
      total += bank;
    }
    const std::vector<std::int64_t> offered = Totals(machine.kind, machine.turbo, machine.colour);
    shipped = shipped && std::ranges::find(offered, total) != offered.end() &&
              admin::BanksFor(total, machine.kind, machine.turbo, machine.colour) == machine.banks;
  }
  Check(shipped, kName, "every shipped machine holds a total that can be chosen, laid out as that total is");
  Check(Totals(admin::MachineType::kNextCube, true, false) == std::vector<std::int64_t>{8, 16, 32, 64, 128} &&
            Totals(admin::MachineType::kNextCube, false, false) == std::vector<std::int64_t>{8, 16, 32, 64} &&
            Totals(admin::MachineType::kNextStation, false, true) == std::vector<std::int64_t>{8, 16, 32} &&
            Totals(admin::MachineType::kNextStation, false, false) == std::vector<std::int64_t>{8, 16, 32},
        kName, "which totals each machine is offered");
  Check(admin::BanksFor(16, admin::MachineType::kNextCube, false, false) == Banks{16, 0, 0, 0} &&
            admin::BanksFor(16, admin::MachineType::kNextCube, true, false) == Banks{8, 8, 0, 0},
        kName, "a total is made of the modules that machine takes");
  Check(admin::BanksFor(128, admin::MachineType::kNextStation, false, false) == Banks{16, 16, 0, 0}, kName,
        "a total the machine cannot hold becomes the largest it can");
  Check(admin::BanksFor(1, admin::MachineType::kNextCube, true, false) == Banks{8, 0, 0, 0} &&
            admin::BanksFor(admin::ReadWhole("not a number"), admin::MachineType::kNextCube, true, false) == Banks{8, 0, 0, 0},
        kName, "a total below the smallest, or none, becomes the smallest");
}

void TestDspAndDrives() {
  Machine unnamed = Cube();
  unnamed.dsp = admin::DspNamed("grosser Chip");
  Check(Settled(unnamed).dsp == Dsp::kPlain, kName, "a DSP nobody named becomes the plain one");
  Machine odd = Cube();
  odd.dsp_memory = 48;
  Machine odd_computer = odd;
  odd_computer.kind = admin::MachineType::kNextComputer;
  Check(Settled(odd).dsp_memory == admin::kDspMemoryExpanded && Settled(odd_computer).dsp_memory == admin::kDspMemoryPlain, kName,
        "a DSP memory the machine cannot have becomes the one it has");
  Machine floppy = Cube();
  floppy.kind = admin::MachineType::kNextComputer;
  floppy.floppy = true;
  Machine optical = Cube();
  optical.kind = admin::MachineType::kNextStation;
  optical.optical = true;
  Machine turbo_optical = Cube();
  turbo_optical.turbo = true;
  turbo_optical.optical = true;
  Check(!Settled(floppy).floppy && !Settled(optical).optical && !Settled(turbo_optical).optical, kName,
        "a drive the machine never had goes");
  Machine paired = Cube();
  paired.kind = admin::MachineType::kNextComputer;
  paired.socket = Socket::kTwistedPair;
  Machine cube_paired = Cube();
  cube_paired.socket = Socket::kTwistedPair;
  Machine unknown_socket = Cube();
  unknown_socket.socket = admin::SocketNamed("coax");
  Check(Settled(paired).socket == Socket::kThinWire && Settled(cube_paired).socket == Socket::kTwistedPair &&
            Settled(unknown_socket).socket == Socket::kThinWire,
        kName, "the 1988 machine has no twisted pair socket, and a socket nobody named is thin wire");
}

void TestSettlingTwice() {
  Machine machine = Cube();
  machine.kind = admin::MachineType::kNextStation;
  machine.colour = true;
  machine.dimensions = admin::kOneBoard;
  machine.banks = {3, 0, 9, 40};
  machine.mhz = 0;
  machine.dsp = std::nullopt;
  machine.socket = std::nullopt;
  const admin::SettledMachine once = Settle(machine);
  Check(Settle(once.Get()) == once, kName, "settling a settled machine changes nothing");
}

void TestConsole() {
  Check(admin::ConsoleSlot({0, 0, 0}) == 0 && admin::ConsoleSlot({32, 0, 0}) == 2 && admin::ConsoleSlot({0, 32, 0}) == 4 &&
            admin::ConsoleSlot({0, 0, 32}) == 6 && admin::ConsoleSlot({32, 32, 0}) == 2,
        kName, "the console follows the first board there is");
  Check(admin::kDimensionSlots == std::array<std::int64_t, admin::kDimensionBoards>{2, 4, 6}, kName,
        "the boards answer from slots 2, 4 and 6");
}

}  // namespace

int main() {
  TestCatalogue();
  TestCasesAndNames();
  TestMachineTypeConversions();
  TestNumbersFromText();
  TestColourTurboAndBoards();
  TestClocks();
  TestBanks();
  TestRowsOfSizes();
  TestBankSizes();
  TestTotals();
  TestDspAndDrives();
  TestSettlingTwice();
  TestConsole();
  return prvsly::test::Finish();
}
