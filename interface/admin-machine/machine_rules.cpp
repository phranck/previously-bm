/**
 * @file machine_rules.cpp
 * @brief What a machine can hold: see `machine_rules.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-machine/machine_rules.hpp"

#include "core/next/next_choices.hpp"

#include <algorithm>

namespace prvsly::admin {

namespace {

/// What `ModelName()` answers for a machine type nobody knows.
constexpr std::string_view kUnknownModel = "?";
/// The case of the cubes and of any type nobody knows.
constexpr std::string_view kCubeCase = "cube";
/// The case of the NeXTstation.
constexpr std::string_view kStationCase = "station";
/// A bank a plain station cannot reach: it offers an empty socket alone.
constexpr std::array<std::int64_t, 1> kUnreachableBank{0};

/**
 * @brief The board `core/next/next_choices.hpp` lays a machine's memory out
 *        for.
 * @param kind The machine type; any type but the station is a cube.
 * @return `Station` for `MachineType::kNextStation`, `Cube030` for `MachineType::kNextComputer`, and
 *         `Cube040` for any other type.
 */
next::Model ModelOf(MachineType kind) {
  if (kind == MachineType::kNextStation) {
    return next::Model::Station;
  }
  return kind == MachineType::kNextComputer ? next::Model::Cube030 : next::Model::Cube040;
}

/**
 * @brief What a bank takes, the first bank nothing below `kBootableBankMb`.
 * @param sizes What a bank of this machine takes, empty first and ascending.
 * @param bank Which bank, from `0`.
 * @param reachable How many banks the machine has.
 * @return The sizes the bank offers, a view of @p sizes or of
 *         `kUnreachableBank`.
 */
std::span<const std::int64_t> SizesFor(std::span<const std::int64_t> sizes, std::size_t bank, std::size_t reachable) {
  if (bank >= reachable) {
    return kUnreachableBank;
  }
  if (bank == kFirstBank) {
    const auto bootable = std::ranges::find_if(sizes, [](std::int64_t size) { return size >= kBootableBankMb; });
    return sizes.subspan(static_cast<std::size_t>(bootable - sizes.begin()));
  }
  return sizes;
}

}  // namespace

std::string_view ModelName(MachineType kind) {
  if (kind == MachineType::kUnknown) {
    return kUnknownModel;
  }
  const std::optional<std::size_t> plain = next::MachineOf(ModelOf(kind), false, false);
  return plain ? next::kMachines.at(*plain).name : kUnknownModel;
}

std::string_view EnclosureOf(MachineType kind) { return kind == MachineType::kNextStation ? kStationCase : kCubeCase; }

std::array<std::span<const std::int64_t>, kBanks> BankSizes(MachineType kind, bool turbo, bool colour) {
  std::span<const std::int64_t> sizes = kPlainBankSizes;
  if (turbo) {
    sizes = kTurboBankSizes;
  } else if (colour) {
    sizes = kColourBankSizes;
  }
  const std::size_t reachable = kind == MachineType::kNextStation && !turbo && !colour ? kStationPlainBanks : kBanks;
  std::array<std::span<const std::int64_t>, kBanks> offered{};
  for (std::size_t bank = 0; bank < kBanks; ++bank) {
    offered.at(bank) = SizesFor(sizes, bank, reachable);
  }
  return offered;
}

MemoryTotals MemoryTotalsOf(MachineType kind, bool turbo, bool colour) {
  const next::Machine board{.model = ModelOf(kind), .turbo = turbo, .color = colour};
  const std::span<const next::Banks> layouts = next::MemoryOf(board);
  MemoryTotals offered{};
  for (const next::Banks &layout : layouts) {
    MemoryTotal &total = offered.totals.at(offered.count);
    total.megabytes = next::kMemorySizes.at(offered.count).megabytes;
    std::ranges::copy(layout, total.banks.begin());
    ++offered.count;
  }
  return offered;
}

Banks BanksFor(std::optional<std::int64_t> total, MachineType kind, bool turbo, bool colour) {
  const MemoryTotals offered = MemoryTotalsOf(kind, turbo, colour);
  const std::span<const MemoryTotal> totals = offered.Offered();
  const std::int64_t wanted = total.value_or(totals.front().megabytes);
  const MemoryTotal *fits = &totals.front();
  for (const MemoryTotal &candidate : totals) {
    if (candidate.megabytes <= wanted) {
      fits = &candidate;
    }
  }
  return fits->banks;
}

std::span<const std::int64_t> ClocksFor(unsigned arm_megahertz) {
  // The editor already includes both original speeds among its standard choices.
  static constexpr auto clocks = [] {
    std::array<std::int64_t, kBaseClocks.size() + next::kCpuClocks.size() - 1> values{};
    const auto extra = std::ranges::copy(kBaseClocks, values.begin()).out;
    std::ranges::transform(std::span{next::kCpuClocks}.subspan(1), extra, &next::CpuClock::megahertz);
    return values;
  }();
  return std::span{clocks}.first(kBaseClocks.size() + next::CpuClocksFor(arm_megahertz) - 1);
}

std::int64_t DefaultClock(bool turbo) { return turbo ? kTurboMhz : kPlainMhz; }

std::int64_t DefaultDspMemory(MachineType kind) { return kind == MachineType::kNextComputer ? kDspMemoryPlain : kDspMemoryExpanded; }

bool TakesAFloppy(MachineType kind) { return kind != MachineType::kNextComputer; }

bool TakesAnOpticalDrive(MachineType kind, bool turbo) { return kind != MachineType::kNextStation && !turbo; }

bool TakesTwistedPair(MachineType kind) { return kind != MachineType::kNextComputer; }

bool TakesADimension(MachineType kind) { return kind != MachineType::kNextStation; }

std::int64_t ConsoleSlot(const Dimensions &dimensions) {
  for (std::size_t board = 0; board < kDimensionBoards; ++board) {
    if (dimensions.at(board) != 0) {
      return DimensionSlot(board);
    }
  }
  return kConsoleOnTheMachine;
}

}  // namespace prvsly::admin
