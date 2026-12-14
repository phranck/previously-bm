/**
 * @file machine_editor.hpp
 * @brief The Config Editor's side of a machine: what it sends, what that
 *        settles into, and what may be chosen beside it.
 *
 * The editor draws one control per choice and holds no rule. What a choice
 * turns into is `Drafted()`, which settles it, and which choices there are at
 * all is `OffersOf()`, so an interface can never offer a machine Previous
 * would correct underneath it.
 *
 * Pure, so `machine_editor_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_MACHINE_MACHINE_EDITOR_HPP_
#define PRVSLY_INTERFACE_ADMIN_MACHINE_MACHINE_EDITOR_HPP_

#include "interface/admin-machine/machine_catalogue.hpp"
#include "interface/admin-machine/machine_rules.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace prvsly::admin {

/**
 * @brief A machine as the editor sends it, on a query string.
 *
 * Every value is text, and a value the query does not name is
 * `std::nullopt`. A flag is `true` where the query says `"1"`; the caller
 * reads it so. The clock, the DSP and the DSP's memory arrive as nothing
 * whenever the editor has just changed the type or a board, because Previous
 * writes all three afresh at both moments.
 */
struct Draft {
  std::optional<std::string_view> kind{};        ///< The machine type, as a number; none reads as `MachineType::kNextCube`.
  bool turbo = false;                            ///< Whether a turbo board is asked for; `false` by default.
  bool colour = false;                           ///< Whether the color board is; `false` by default.
  std::optional<std::string_view> dimensions{};  ///< Each NeXTdimension board's memory, comma separated, in slot order; none is no board.
  std::optional<std::string_view> mhz{};         ///< The clock in megahertz; none is no clock, which `Settle()` replaces.
  std::optional<std::string_view> memory{};      ///< The total of memory in megabytes; read only where `banks` is none.
  std::optional<std::string_view> banks{};       ///< The four banks, comma separated, where they were chosen one at a time.
  std::optional<std::string_view> dsp{};         ///< The DSP's name, as `DspName()`; any other text is none of them.
  std::optional<std::string_view> dsp_memory{};  ///< The DSP's memory in kilobytes.
  bool floppy = false;                           ///< Whether it has a floppy drive; `false` by default.
  bool optical = false;                          ///< Whether it has a magneto-optical drive; `false` by default.
  bool ethernet = false;                         ///< Whether it is on the network; `false` by default.
  std::optional<std::string_view> socket{};      ///< The socket's name, as `SocketName()`; any other text is none of them.
  bool printer = false;                          ///< Whether the printer port is in use; `false` by default.
};

/**
 * @brief The machine a draft settles into.
 *
 * Each number is read as `WholeOr()` reads it; a row of sizes is split at its
 * commas and each part read so, a part that is no number being `0`. Banks
 * named one at a time win over the total, because they are the finer choice.
 * Without them the total becomes the banks of `BanksFor()`, for the machine
 * the flags turned out to be, since they decide which totals there are.
 *
 * @param draft What the editor sent.
 * @return The settled machine.
 */
[[nodiscard]] SettledMachine Drafted(const Draft &draft);

/** @brief A machine type the editor offers, with the name its cell is labeled with. */
struct KindOffer {
  MachineType kind = MachineType::kNextCube;  ///< The type; `MachineType::kNextCube` by default.
  std::string_view model{};       ///< `ModelName()` of it; empty by default.
};

/** @brief What may be chosen for a machine like one, one entry per control the editor draws. */
struct Offers {
  std::array<KindOffer, 3> kinds{};                                ///< The three machine types, always all three; empty by default.
  bool turbo = false;                                              ///< Whether a turbo board may be seated; `false` by default.
  bool colour = false;                                             ///< Whether the color board may be seated; `false` by default.
  std::span<const std::int64_t> dimension_slots{};                 ///< The slots that can hold a NeXTdimension, or none; none by default.
  std::span<const std::int64_t> dimension_memory{};                ///< What one board's memory can be, `kDimensionMemory`; none by default.
  std::span<const std::int64_t> clocks{};                          ///< The clocks, `ClocksFor()`; none by default.
  MemoryTotals memory{};                                           ///< The totals of memory, `MemoryTotalsOf()`; none by default.
  std::array<std::span<const std::int64_t>, kBanks> banks{};       ///< What each bank takes, `BankSizes()`; none by default.
  std::span<const Dsp> dsps{};                                     ///< The three DSPs, `kDsps`; none by default.
  std::span<const std::int64_t> dsp_memory{};                      ///< The DSP's memories, or none where there is no DSP; none by default.
  bool floppy = false;                                             ///< Whether the machine can have a floppy drive; `false` by default.
  bool optical = false;                                            ///< Whether it can have a magneto-optical drive; `false` by default.
  bool ethernet = false;                                           ///< Whether the network can be switched: always, so `true` from `OffersOf()`.
  bool printer = false;                                            ///< Whether the printer port can be switched: always, so `true` from `OffersOf()`.
  std::span<const Socket> sockets{};                               ///< The sockets, none off the network, thin wire alone on the 1988 machine; none by default.
};

/**
 * @brief What may be chosen beside a machine.
 *
 * A turbo board on every type but the 1988 machine, color on the station
 * alone, a NeXTdimension in slots `2`, `4` and `6` on every type but the
 * station; the clocks the host supports, totals and bank sizes the boards take;
 * every DSP, and its memories where there is one; the drives the machine can
 * have; the network and the printer port always; and the sockets the machine
 * has while it is on the network.
 *
 * @param machine A settled machine.
 * @param arm_megahertz Highest ARM clock in MHz, or zero when unknown.
 * @return Its offers; every view is of a constant.
 */
[[nodiscard]] Offers OffersOf(const SettledMachine &machine, unsigned arm_megahertz = 0);

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_MACHINE_MACHINE_EDITOR_HPP_
