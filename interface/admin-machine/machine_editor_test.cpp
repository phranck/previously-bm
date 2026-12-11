//
// machine_editor_test.cpp
//
// Tests the Config Editor's side of a machine
// (interface/admin-machine/machine_editor.hpp): what a draft settles into and
// what may be chosen beside a machine. The cases are those of the Python
// admin's tests/test_machines.py about drafted() and offers().
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/admin-machine/machine_editor.hpp"
#include "interface/admin-machine/machine_settings.hpp"
#include "core/testing/check.hpp"

#include <algorithm>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace {

using prvsly::admin::Banks;
using prvsly::admin::Draft;
using prvsly::admin::Machine;
using prvsly::test::Check;
namespace admin = prvsly::admin;

constexpr const char *kName = "machine editor";

/// What a draft settles into.
Machine Drafted(const Draft &draft) { return admin::Drafted(draft).Get(); }

/// What may be chosen beside a catalogue machine.
admin::Offers OffersOf(std::string_view identifier) { return admin::OffersOf(admin::Settle(admin::FindMachine(identifier)->machine)); }

/// What may be chosen beside a machine somebody put together.
admin::Offers OffersOf(const Machine &machine) { return admin::OffersOf(admin::Settle(machine)); }

/// A view as a list, to compare.
template <typename Element>
std::vector<Element> List(std::span<const Element> view) {
  return {view.begin(), view.end()};
}

/// The four banks added up.
std::int64_t Sum(const Banks &banks) {
  std::int64_t sum = 0;
  for (const std::int64_t bank : banks) {
    sum += bank;
  }
  return sum;
}

void TestDrafts() {
  const Machine whole = Drafted({.kind = "2", .turbo = true, .colour = true, .mhz = "40", .memory = "128"});
  Check(whole.kind == admin::MachineType::kNextStation && whole.turbo && whole.colour && whole.mhz == 40 && whole.banks == Banks{32, 32, 32, 32}, kName,
        "a draft is the controls and what follows from them");
  const Machine text = Drafted({.kind = "2", .turbo = true, .colour = true, .mhz = "40", .memory = "32"});
  Check(text.kind == admin::MachineType::kNextStation && text.mhz == 40 && Sum(text.banks) == 32, kName, "a draft arrives as text and is read as numbers");
  Check(Drafted({.kind = "1", .turbo = true, .memory = "32"}).mhz == admin::kTurboMhz && Drafted({.kind = "1", .memory = "32"}).mhz == admin::kPlainMhz,
        kName, "a draft that names no clock gets the one its boards give it");
  Check(!Drafted({.kind = "1", .colour = true, .memory = "16"}).colour &&
            Drafted({.kind = "2", .dimensions = "32,0,0", .memory = "16"}).dimensions == admin::kNoBoards &&
            !Drafted({.kind = "0", .turbo = true, .memory = "16"}).turbo,
        kName, "a draft that asks for what Previous refuses comes back without it");
  const admin::SettledMachine plain_at_nitro = admin::Drafted({.kind = "1", .mhz = "40", .memory = "16"});
  Check(plain_at_nitro.Get().mhz == admin::kNitroMhz && prvsly::ValueOf(admin::SettingsOf(plain_at_nitro), "System", "nCpuFreq") == "40" &&
            !admin::Describe(admin::SettingsOf(plain_at_nitro)).nitro,
        kName, "the Control Board's 40 MHz without a turbo board stays, and is no Nitro");
  const Machine cube = Drafted({.kind = "1", .colour = true, .memory = "64"});
  const Machine computer = Drafted({.kind = "0", .turbo = true, .memory = "16"});
  Check(!cube.colour && cube.banks == Banks{16, 16, 16, 16} && computer.banks == Banks{16, 0, 0, 0}, kName,
        "the memory follows the machine the draft turned out to be");
  const Machine colour = Drafted({.kind = "2", .colour = true, .memory = "32"});
  Check(colour.colour && !colour.turbo && colour.banks == Banks{8, 8, 8, 8}, kName, "a color station is laid out in the color board's modules");
  Check(Drafted({}).kind == admin::MachineType::kNextCube && Drafted({.kind = "a cube"}).kind == admin::MachineType::kNextCube, kName,
        "a draft that names no type, or no number, is a cube");
  Check(Drafted({.kind = "-1"}).kind == admin::MachineType::kUnknown && Drafted({.kind = "99"}).kind == admin::MachineType::kUnknown, kName,
        "a negative or unknown query value never becomes a valid machine");
  Check(Drafted({.memory = "not a number"}).banks == Banks{4, 4, 0, 0} && Drafted({}).banks == Banks{4, 4, 0, 0}, kName,
        "no total, or no number, is the smallest");
}

void TestBanksAndBoards() {
  const admin::SettledMachine three = admin::Drafted({.kind = "1", .dimensions = "16,32,64", .memory = "64"});
  const prvsly::Settings written = admin::SettingsOf(three);
  Check(three.Get().dimensions == admin::Dimensions{16, 32, 64} && prvsly::ValueOf(written, "Dimension", "bEnabled0") == "TRUE" &&
            prvsly::ValueOf(written, "Dimension", "bEnabled1") == "TRUE" && prvsly::ValueOf(written, "Dimension", "bEnabled2") == "TRUE",
        kName, "three boards fit in one cube");
  Check(Drafted({.kind = "1", .dimensions = "20, x"}).dimensions == admin::Dimensions{16, 0, 0} &&
            Drafted({.kind = "1", .dimensions = ""}).dimensions == admin::kNoBoards,
        kName, "a board's size is read from the row, a part that is no number no board, and an empty row no boards");
  const Machine chosen = Drafted({.kind = "1", .banks = "16,4,0,0"});
  Check(chosen.banks == Banks{16, 4, 0, 0} && Sum(chosen.banks) == 20, kName, "a bank can be chosen on its own, banks arriving as text");
  Check(Drafted({.kind = "1", .banks = "3,0,0,0"}).banks == Banks{4, 0, 0, 0} &&
            Drafted({.kind = "2", .banks = "16,16,16,16"}).banks == Banks{16, 16, 0, 0},
        kName, "a bank chosen on its own is still held to what the machine takes");
  Check(Drafted({.kind = "1", .memory = "64", .banks = "4,0,0,0"}).banks == Banks{4, 0, 0, 0}, kName, "naming the banks wins over the total");
  Check(Drafted({.kind = "1", .memory = "64"}).banks == Banks{16, 16, 16, 16} &&
            Drafted({.kind = "1", .memory = "64", .banks = ""}).banks == Banks{16, 16, 16, 16},
        kName, "no bank named leaves the total in charge");
  Check(Drafted({.kind = "1", .banks = "16"}).banks == Banks{16, 0, 0, 0} &&
            Drafted({.kind = "1", .banks = "16,16,16,16,16"}).banks == Banks{16, 16, 16, 16} &&
            Drafted({.kind = "1", .banks = ", sixteen,16"}).banks == Banks{4, 0, 16, 0},
        kName, "a row with the wrong number of banks gets four, and a part that is no number is empty");
}

void TestDspAndSocket() {
  Check(Drafted({.dsp = "with-rom", .dsp_memory = "24"}).dsp == admin::Dsp::kWithRom &&
            Drafted({.dsp = "with-rom", .dsp_memory = "24"}).dsp_memory == admin::kDspMemoryPlain,
        kName, "a DSP and its memory are taken as named");
  Check(Drafted({.dsp = "grosser Chip"}).dsp == admin::Dsp::kPlain && Drafted({}).dsp_memory == admin::kDspMemoryExpanded &&
            Drafted({.kind = "0"}).dsp_memory == admin::kDspMemoryPlain,
        kName, "a DSP nobody named and no memory are what the machine has");
  Check(Drafted({.ethernet = true, .socket = "twisted-pair"}).socket == admin::Socket::kTwistedPair &&
            Drafted({.ethernet = true, .socket = "coax"}).socket == admin::Socket::kThinWire && !Drafted({}).ethernet,
        kName, "a socket is taken as named, any other is thin wire, and nothing named is off the network");
  const Machine fitted = Drafted({.floppy = true, .optical = true, .printer = true});
  const Machine floppy = Drafted({.floppy = true});
  Check(fitted.floppy && fitted.optical && fitted.printer && !Drafted({}).floppy && floppy.floppy && !floppy.optical, kName,
        "the drives and the printer are taken as asked");
}

void TestOffers() {
  Check(!OffersOf("next-computer").turbo && OffersOf("nextcube").turbo, kName, "the 1988 machine offers no turbo board");
  const admin::Offers station = OffersOf("nextstation");
  const admin::Offers cube = OffersOf("nextcube");
  Check(station.colour && station.dimension_slots.empty() && !cube.colour && List(cube.dimension_slots) == std::vector<std::int64_t>{2, 4, 6},
        kName, "only a station offers color and only a cube a NeXTdimension");
  Check(List(cube.dimension_memory) == std::vector<std::int64_t>{4, 16, 32, 64}, kName, "a board's memory is offered in four sizes");
  Check(List(cube.clocks) == std::vector<std::int64_t>{16, 20, 25, 33} && List(OffersOf("next-computer").clocks) == std::vector<std::int64_t>{16, 20, 25, 33} &&
            List(OffersOf("nextcube-turbo").clocks) == std::vector<std::int64_t>{16, 20, 25, 33, 40},
        kName, "a clock is offered only where there is a turbo board");
  bool dsps = true;
  bool kinds = true;
  bool held = true;
  for (const admin::CatalogueMachine &entry : admin::kCatalogue) {
    const admin::Offers offered = admin::OffersOf(admin::Settle(entry.machine));
    dsps = dsps && List(offered.dsps) == std::vector<admin::Dsp>{admin::Dsp::kNone, admin::Dsp::kPlain, admin::Dsp::kWithRom};
    kinds = kinds && offered.kinds.at(0).kind == admin::MachineType::kNextComputer && offered.kinds.at(0).model == "NeXT Computer" &&
            offered.kinds.at(1).kind == admin::MachineType::kNextCube && offered.kinds.at(1).model == "NeXTcube" &&
            offered.kinds.at(2).kind == admin::MachineType::kNextStation && offered.kinds.at(2).model == "NeXTstation";
    const std::span<const admin::MemoryTotal> totals = offered.memory.Offered();
    held = held && std::ranges::any_of(offered.kinds, [&](const admin::KindOffer &kind) { return kind.kind == entry.machine.kind; }) &&
           std::ranges::any_of(totals, [&](const admin::MemoryTotal &total) { return total.megabytes == Sum(entry.machine.banks); }) &&
           std::ranges::find(offered.clocks, entry.machine.mhz) != offered.clocks.end();
  }
  Check(dsps, kName, "every machine is offered all three DSPs");
  Check(kinds, kName, "every machine type is offered always, with its model's name");
  Check(held, kName, "what is offered is what the machine in hand holds");
  Machine none = Machine{.banks = {16, 16, 16, 16}};
  none.dsp = admin::Dsp::kNone;
  Machine plain = Machine{.banks = {16, 16, 16, 16}};
  Check(OffersOf(none).dsp_memory.empty() && List(OffersOf(plain).dsp_memory) == std::vector<std::int64_t>{24, 96}, kName,
        "the DSP's memory is offered only where there is a chip");
  using Sizes = std::vector<std::vector<std::int64_t>>;
  const auto banks = [](const admin::Offers &offered) {
    Sizes sizes;
    for (const std::span<const std::int64_t> bank : offered.banks) {
      sizes.push_back(List(bank));
    }
    return sizes;
  };
  Check(banks(cube) == Sizes{{4, 16}, {0, 1, 4, 16}, {0, 1, 4, 16}, {0, 1, 4, 16}} && banks(station) == Sizes{{4, 16}, {0, 1, 4, 16}, {0}, {0}},
        kName, "what each bank takes is offered, four of them always");
  std::vector<std::int64_t> totals;
  for (const admin::MemoryTotal &total : cube.memory.Offered()) {
    totals.push_back(total.megabytes);
  }
  Check(totals == std::vector<std::int64_t>{8, 16, 32, 64}, kName, "the totals a cube is offered");
  Check(!OffersOf("next-computer").floppy && OffersOf("next-computer").optical && cube.optical && !OffersOf("nextcube-turbo").optical &&
            !station.optical && cube.floppy,
        kName, "the 1988 machine has the optical drive and no floppy, and a turbo board drops the optical drive");
  Check(cube.ethernet && cube.printer && station.ethernet && station.printer, kName, "the network and the printer can always be switched");
  Machine computer = Machine{.kind = admin::MachineType::kNextComputer};
  Machine connected = Machine{};
  Machine off = Machine{.ethernet = false};
  Check(List(OffersOf(computer).sockets) == std::vector<admin::Socket>{admin::Socket::kThinWire} &&
            List(OffersOf(connected).sockets) == std::vector<admin::Socket>{admin::Socket::kThinWire, admin::Socket::kTwistedPair} &&
            OffersOf(off).sockets.empty(),
        kName, "the 1988 machine has no twisted pair socket, and a machine off the network is offered none");
}

}  // namespace

int main() {
  TestDrafts();
  TestBanksAndBoards();
  TestDspAndSocket();
  TestOffers();
  return prvsly::test::Finish();
}
