/**
 * @file machine_catalogue.cpp
 * @brief The machines the admin offers and `Settle()`: see
 *        `machine_catalogue.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-machine/machine_catalogue.hpp"

#include "core/next/next_choices.hpp"
#include "core/numbers/whole_number.hpp"
#include "core/settings/config_text.hpp"
#include "core/text/trim.hpp"
#include "interface/admin-machine/machine_rules.hpp"

#include <algorithm>

namespace prvsly::admin {

namespace {

/// The sign `int()` takes before a number besides `-`, which `WholeNumber()`
/// does not.
constexpr char kPlus = '+';
/// The sign of a negative number.
constexpr char kMinus = '-';

/// Each DSP with the name it goes by, in `kDsps`' order.
constexpr std::array<std::string_view, kDsps.size()> kDspNames{"none", "plain", "with-rom"};
/// Each socket with the name it goes by, in `kSockets`' order.
constexpr std::array<std::string_view, kSockets.size()> kSocketNames{"thin-wire", "twisted-pair"};

/**
 * @brief One bank held to a size it takes, as `Configuration_CheckMemory`
 *        rounds it.
 * @param wanted What was asked for, in megabytes, any number.
 * @param sizes What that bank offers, ascending, as `BankSizes()` answers.
 * @return The first size no smaller than @p wanted, capped at the largest;
 *         for nothing or less, `0` where the bank offers it and its smallest
 *         size otherwise, which keeps the first bank bootable.
 */
std::int64_t BankOf(std::int64_t wanted, std::span<const std::int64_t> sizes) {
  if (wanted <= 0) {
    return std::ranges::find(sizes, 0) != sizes.end() ? 0 : sizes.front();
  }
  const auto fits = std::ranges::find_if(sizes, [wanted](std::int64_t size) { return wanted <= size; });
  return fits != sizes.end() ? *fits : sizes.back();
}

/**
 * @brief One NeXTdimension board's memory, held to a total it can have.
 * @param wanted What was asked for, in megabytes, any number.
 * @return The largest of `kDimensionMemory` no bigger than @p wanted, or `0`,
 *         no board, below the smallest.
 */
std::int64_t DimensionMemoryOf(std::int64_t wanted) {
  std::int64_t fits = 0;
  for (const std::int64_t size : kDimensionMemory) {
    if (size <= wanted) {
      fits = size;
    }
  }
  return fits;
}

/**
 * @brief The first sizes of a row, `0` for each one it lacks.
 * @tparam Count How many there are.
 * @param sizes The row, any length.
 * @return The first @p Count of @p sizes, the rest `0`.
 */
template <std::size_t Count>
std::array<std::int64_t, Count> FirstSizes(std::span<const std::int64_t> sizes) {
  std::array<std::int64_t, Count> first{};
  std::ranges::copy(sizes.first(std::min(sizes.size(), Count)), first.begin());
  return first;
}

/**
 * @brief Whether a list holds a number.
 * @param numbers The list.
 * @param number The number looked for.
 * @return `true` if it does.
 */
bool Holds(std::span<const std::int64_t> numbers, std::int64_t number) { return std::ranges::find(numbers, number) != numbers.end(); }

}  // namespace

std::string_view DspName(Dsp dsp) { return kDspNames.at(static_cast<std::size_t>(dsp)); }

std::optional<Dsp> DspNamed(std::string_view name) {
  const auto found = std::ranges::find(kDspNames, name);
  if (found == kDspNames.end()) {
    return std::nullopt;
  }
  return kDsps.at(static_cast<std::size_t>(found - kDspNames.begin()));
}

std::string_view SocketName(Socket socket) { return kSocketNames.at(static_cast<std::size_t>(socket)); }

std::optional<Socket> SocketNamed(std::string_view name) {
  const auto found = std::ranges::find(kSocketNames, name);
  if (found == kSocketNames.end()) {
    return std::nullopt;
  }
  return kSockets.at(static_cast<std::size_t>(found - kSocketNames.begin()));
}

SettledMachine Settle(const Machine &machine) {
  Machine settled = machine;
  settled.turbo = machine.turbo && machine.kind != MachineType::kNextComputer;
  settled.colour = machine.colour && machine.kind == MachineType::kNextStation;
  // The clock and the DSP are what Previous does not check against the machine
  // at start; its own dialog writes all three afresh whenever the type or a
  // board changes, so a machine holding one it is not offered gets its own.
  // A step of the F12 menu's CPU clock (`next::kCpuClocks`) that is none of
  // `kClocks` stays, as the admin would otherwise undo it with any other
  // change; 40 MHz follows the turbo board as the Nitro's clock.
  const bool menu_step = next::IsCpuClockStep(machine.mhz) && !Holds(kClocks, machine.mhz);
  if (!Holds(ClocksFor(settled.turbo), machine.mhz) && !menu_step) {
    settled.mhz = DefaultClock(settled.turbo);
  }
  for (std::size_t board = 0; board < kDimensionBoards; ++board) {
    settled.dimensions.at(board) = TakesADimension(machine.kind) ? DimensionMemoryOf(machine.dimensions.at(board)) : 0;
  }
  const auto sizes = BankSizes(machine.kind, settled.turbo, settled.colour);
  for (std::size_t bank = 0; bank < kBanks; ++bank) {
    settled.banks.at(bank) = BankOf(machine.banks.at(bank), sizes.at(bank));
  }
  settled.dsp = machine.dsp.value_or(Dsp::kPlain);
  if (!Holds(kDspMemories, machine.dsp_memory)) {
    settled.dsp_memory = DefaultDspMemory(machine.kind);
  }
  settled.floppy = machine.floppy && TakesAFloppy(machine.kind);
  settled.optical = machine.optical && TakesAnOpticalDrive(machine.kind, settled.turbo);
  const bool socket_allowed = machine.socket.has_value() && (*machine.socket != Socket::kTwistedPair || TakesTwistedPair(machine.kind));
  settled.socket = socket_allowed ? *machine.socket : Socket::kThinWire;
  return SettledMachine(settled);
}

Banks BanksFrom(std::span<const std::int64_t> sizes) { return FirstSizes<kBanks>(sizes); }

Dimensions DimensionsFrom(std::span<const std::int64_t> sizes) { return FirstSizes<kDimensionBoards>(sizes); }

const CatalogueMachine *FindMachine(std::string_view identifier) {
  const auto found = std::ranges::find(kCatalogue, identifier, &CatalogueMachine::identifier);
  return found != kCatalogue.end() ? &*found : nullptr;
}

std::optional<std::int64_t> ReadWhole(std::optional<std::string_view> text) {
  if (!text) {
    return std::nullopt;
  }
  std::string_view digits = TrimmedText(*text, kPythonBlanks);
  // WholeNumber() takes a '-' and no '+', and a '+' before a '-' is no number.
  if (digits.starts_with(kPlus)) {
    digits.remove_prefix(1);
    if (digits.starts_with(kMinus)) {
      return std::nullopt;
    }
  }
  return WholeNumber<std::int64_t>(digits);
}

std::int64_t WholeOr(std::optional<std::string_view> text, std::int64_t fallback) { return ReadWhole(text).value_or(fallback); }

}  // namespace prvsly::admin
