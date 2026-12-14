/**
 * @file machine_editor.cpp
 * @brief The Config Editor's side of a machine: see `machine_editor.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-machine/machine_editor.hpp"

#include <vector>

namespace prvsly::admin {

namespace {

/// What separates the sizes of a row on a query string.
constexpr char kSizeSeparator = ',';
/// The clock of a draft that names none, which no machine is offered, so
/// `Settle()` gives it the one its boards give it.
constexpr std::int64_t kNoClock = 0;
/// A size or a DSP memory that is no number: `0`, an empty bank, no board, or
/// no memory `Settle()` keeps.
constexpr std::int64_t kNoSize = 0;
/// The three machine types the editor offers, in Previous's order.
constexpr std::array<MachineType, 3> kKinds{MachineType::kNextComputer, MachineType::kNextCube, MachineType::kNextStation};
/// How many sockets the 1988 machine has: thin wire alone, the first of `kSockets`.
constexpr std::size_t kSocketsWithoutTwistedPair = 1;

/**
 * @brief A row of sizes the editor named one at a time.
 * @param row The row, its sizes separated by commas; none, or an empty one,
 *        where the editor said nothing about them.
 * @return Each part as `WholeOr()` reads it, `kNoSize` for one that is no
 *         number; `std::nullopt` where nothing was named.
 */
std::optional<std::vector<std::int64_t>> SizesAskedFor(std::optional<std::string_view> row) {
  if (!row || row->empty()) {
    return std::nullopt;
  }
  std::vector<std::int64_t> sizes;
  std::string_view rest = *row;
  for (std::size_t comma = rest.find(kSizeSeparator); comma != std::string_view::npos; comma = rest.find(kSizeSeparator)) {
    sizes.push_back(WholeOr(rest.substr(0, comma), kNoSize));
    rest.remove_prefix(comma + 1);
  }
  sizes.push_back(WholeOr(rest, kNoSize));
  return sizes;
}

}  // namespace

SettledMachine Drafted(const Draft &draft) {
  const std::optional<std::vector<std::int64_t>> banks = SizesAskedFor(draft.banks);
  const std::vector<std::int64_t> dimensions = SizesAskedFor(draft.dimensions).value_or(std::vector<std::int64_t>{});
  const Machine machine{
      .kind = MachineTypeFrom(WholeOr(draft.kind, MachineTypeNumber(MachineType::kNextCube))),
      .turbo = draft.turbo,
      .mhz = WholeOr(draft.mhz, kNoClock),
      .colour = draft.colour,
      .dimensions = DimensionsFrom(dimensions),
      .banks = banks ? BanksFrom(*banks) : Banks{},
      .dsp = draft.dsp ? DspNamed(*draft.dsp) : std::nullopt,
      .dsp_memory = WholeOr(draft.dsp_memory, kNoSize),
      .floppy = draft.floppy,
      .optical = draft.optical,
      .ethernet = draft.ethernet,
      .socket = draft.socket ? SocketNamed(*draft.socket) : std::nullopt,
      .printer = draft.printer,
  };
  const SettledMachine settled = Settle(machine);
  if (banks) {
    return settled;
  }
  // The total, where no bank was named on its own, after the flags, because
  // they decide which totals there are and what each is made of.
  Machine totalled = settled.Get();
  totalled.banks = BanksFor(ReadWhole(draft.memory), totalled.kind, totalled.turbo, totalled.colour);
  return Settle(totalled);
}

Offers OffersOf(const SettledMachine &settled, unsigned arm_megahertz) {
  const Machine &machine = settled.Get();
  Offers offers{
      .turbo = machine.kind != MachineType::kNextComputer,
      .colour = machine.kind == MachineType::kNextStation,
      .dimension_slots = TakesADimension(machine.kind) ? std::span<const std::int64_t>{kDimensionSlots} : std::span<const std::int64_t>{},
      .dimension_memory = kDimensionMemory,
      .clocks = ClocksFor(arm_megahertz),
      .memory = MemoryTotalsOf(machine.kind, machine.turbo, machine.colour),
      .banks = BankSizes(machine.kind, machine.turbo, machine.colour),
      .dsps = kDsps,
      .dsp_memory = machine.dsp == Dsp::kNone ? std::span<const std::int64_t>{} : std::span<const std::int64_t>{kDspMemories},
      .floppy = TakesAFloppy(machine.kind),
      .optical = TakesAnOpticalDrive(machine.kind, machine.turbo),
      .ethernet = true,
      .printer = true,
  };
  for (std::size_t kind = 0; kind < kKinds.size(); ++kind) {
    offers.kinds.at(kind) = {.kind = kKinds.at(kind), .model = ModelName(kKinds.at(kind))};
  }
  if (machine.ethernet) {
    offers.sockets = TakesTwistedPair(machine.kind) ? std::span<const Socket>{kSockets} : std::span{kSockets}.first(kSocketsWithoutTwistedPair);
  }
  return offers;
}

}  // namespace prvsly::admin
