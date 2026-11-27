/**
 * @file machine_rules.hpp
 * @brief What a machine of a type, with or without its boards, can hold:
 *        its banks, its totals of memory, its clocks, its drives and its
 *        NeXTdimension slots, and the names a person reads for it.
 *
 * `Settle()` holds a machine to these, and the editor's offers are made of
 * them, so the two can never part. The rules are Previous's own, from
 * `Configuration_SetSystemDefaults` and `Configuration_CheckMemory` in its
 * `src/configuration.c` and from the faces of its dialogs.
 *
 * Pure, so `machine_catalogue_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_MACHINE_MACHINE_RULES_HPP_
#define PRVSLY_INTERFACE_ADMIN_MACHINE_MACHINE_RULES_HPP_

#include "interface/admin-machine/machine_catalogue.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::admin {

/**
 * @brief The model's own name, which no language translates.
 * @param kind Any machine type.
 * @return `"NeXT Computer"`, `"NeXTcube"` or `"NeXTstation"`, as Previous's
 *         System dialog labels the three; `"?"` for any other type.
 */
[[nodiscard]] std::string_view ModelName(MachineType kind);

/**
 * @brief Which case a machine type comes in, as the boot ROM draws it.
 * @param kind Any machine type.
 * @return `"station"` for `MachineType::kNextStation`; `"cube"` for the other two and for
 *         a type nobody knows, the case NeXT built first.
 */
[[nodiscard]] std::string_view EnclosureOf(MachineType kind);

/**
 * @brief Which sizes each memory bank takes.
 *
 * A turbo board decides first, then color, then the plain sizes. The first
 * bank offers nothing below `kBootableBankMb`, and a bank a plain station
 * cannot reach offers only `0`, so there are four banks to draw either way.
 *
 * @param kind The machine type.
 * @param turbo Whether a turbo board is seated, as `Settle()` leaves it.
 * @param colour Whether the color board is, as `Settle()` leaves it.
 * @return For each bank in order, its sizes in megabytes, smallest first;
 *         views of constants.
 */
[[nodiscard]] std::array<std::span<const std::int64_t>, kBanks> BankSizes(MachineType kind, bool turbo, bool colour);

/** @brief One total of memory a machine is offered, and how its banks hold it. */
struct MemoryTotal {
  std::int64_t megabytes = 0;  ///< The total; `0` by default.
  Banks banks{};               ///< What each bank holds of it; all `0` by default.
};

/// The most totals of memory any machine is offered: `5`, a turbo board's.
inline constexpr std::size_t kMemoryTotalsMax = 5;

/** @brief The totals of memory a machine is offered, smallest first. */
struct MemoryTotals {
  std::array<MemoryTotal, kMemoryTotalsMax> totals{};  ///< The totals, the first `count` of them used; all empty by default.
  std::size_t count = 0;                               ///< How many there are: `3` to `kMemoryTotalsMax`; `0` by default.

  /**
   * @brief The totals in use.
   * @return The first `count` of `totals`, a view into this object.
   */
  [[nodiscard]] std::span<const MemoryTotal> Offered() const & { return std::span{totals}.first(count); }

  /** @brief Not of a temporary, whose totals would be gone before the view is read. */
  std::span<const MemoryTotal> Offered() const && = delete;
};

/**
 * @brief How much memory a machine can be given, and how its banks hold
 *        each total, as Previous's own memory dialog offers them.
 *
 * Eight to 128 MB in 8 and 32 MB modules with a turbo board; up to 32 MB
 * with the color board, in 8 MB modules, and on a plain station, in 4 and
 * 16 MB modules; up to 64 MB on any other machine, in 4 and 16 MB modules.
 * The layouts are `core/next/next_choices.hpp`'s `MemoryOf()`.
 *
 * @param kind The machine type.
 * @param turbo Whether a turbo board is seated, as `Settle()` leaves it.
 * @param colour Whether the color board is, as `Settle()` leaves it.
 * @return The totals, smallest first, each with its banks.
 */
[[nodiscard]] MemoryTotals MemoryTotalsOf(MachineType kind, bool turbo, bool colour);

/**
 * @brief The four banks a total of memory is made of.
 * @param total How much memory, in megabytes; `std::nullopt` for none named.
 * @param kind The machine type.
 * @param turbo Whether a turbo board is seated, as `Settle()` leaves it.
 * @param colour Whether the color board is, as `Settle()` leaves it.
 * @return The banks of the largest total offered that is no bigger than
 *         @p total, and of the smallest where none is or none was named.
 */
[[nodiscard]] Banks BanksFor(std::optional<std::int64_t> total, MachineType kind, bool turbo, bool colour);

/**
 * @brief Which clocks a machine can run at.
 * @param turbo Whether a turbo board is seated, as `Settle()` leaves it.
 * @return The first `kClocksWithoutTurbo` of `kClocks` without a turbo board,
 *         all of them with one; slowest first.
 */
[[nodiscard]] std::span<const std::int64_t> ClocksFor(bool turbo);

/**
 * @brief What a machine runs at when its clock is not one it can have.
 * @param turbo Whether a turbo board is seated.
 * @return `kTurboMhz` with a turbo board, `kPlainMhz` without.
 */
[[nodiscard]] std::int64_t DefaultClock(bool turbo);

/**
 * @brief How much memory the DSP has where nothing else was chosen.
 * @param kind The machine type.
 * @return `kDspMemoryPlain` for the 1988 machine, `kDspMemoryExpanded` for
 *         any other type.
 */
[[nodiscard]] std::int64_t DefaultDspMemory(MachineType kind);

/**
 * @brief Whether a machine has a floppy drive at all: every type but the
 *        1988 machine, which NeXT sold with the optical drive alone.
 * @param kind The machine type.
 * @return `false` for `MachineType::kNextComputer`, `true` otherwise.
 */
[[nodiscard]] bool TakesAFloppy(MachineType kind);

/**
 * @brief Whether a machine has a magneto-optical drive at all: the cubes
 *        without a turbo board.
 * @param kind The machine type.
 * @param turbo Whether a turbo board is seated, as `Settle()` leaves it.
 * @return `true` for any type but `MachineType::kNextStation` without a turbo board.
 */
[[nodiscard]] bool TakesAnOpticalDrive(MachineType kind, bool turbo);

/**
 * @brief Whether a machine has the twisted pair socket: every type but the
 *        1988 machine, which Previous switches off at every start.
 * @param kind The machine type.
 * @return `false` for `MachineType::kNextComputer`, `true` otherwise.
 */
[[nodiscard]] bool TakesTwistedPair(MachineType kind);

/**
 * @brief Whether a machine can hold a NeXTdimension: every type with a
 *        NeXTbus, so every one but the station.
 * @param kind The machine type.
 * @return `false` for `MachineType::kNextStation`, `true` otherwise.
 */
[[nodiscard]] bool TakesADimension(MachineType kind);

/**
 * @brief Which slot a NeXTdimension board answers from, as `ND_SLOT` in
 *        Previous's `src/dimension/dimension.hpp`.
 * @param board Which board, from `0` to `kDimensionBoards - 1`.
 * @return `board * 2 + 2`: `2`, `4` or `6`.
 */
[[nodiscard]] constexpr std::int64_t DimensionSlot(std::size_t board) {
  constexpr std::int64_t kSlotsPerBoard = 2;
  constexpr std::int64_t kFirstSlot = 2;
  return static_cast<std::int64_t>(board) * kSlotsPerBoard + kFirstSlot;
}

/// The slots a cube's NeXTdimension boards answer from, in order: `2`, `4`, `6`.
inline constexpr std::array<std::int64_t, kDimensionBoards> kDimensionSlots{DimensionSlot(0), DimensionSlot(1), DimensionSlot(2)};

/**
 * @brief Which slot draws the console: the first board there is.
 * @param dimensions Each board's memory, in slot order.
 * @return The slot of the first board with memory, or
 *         `kConsoleOnTheMachine` where there is none.
 */
[[nodiscard]] std::int64_t ConsoleSlot(const Dimensions &dimensions);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_MACHINE_MACHINE_RULES_HPP_
