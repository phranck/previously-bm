/**
 * @file i860_faults.hpp
 * @brief The traps the NeXTdimension's i860 takes for a fault, counted by their kind.
 *
 * The core counts each trap it takes for something other than an external
 * interrupt (`NdI860::Faults()`), the emulator's thread publishes the counts
 * with the speed's reading (`emulator/previous/machine/state.hpp`), and the
 * admin's run state names them, so a client of `GET /api/test/events` learns
 * the moment the i860 takes one. For an instruction access fault and an
 * unknown instruction the core also keeps a snapshot of how it got there
 * (`I860Snapshot`): the last cycles, the registers, and what last wrote each
 * floating-point register. The board's adapter writes it to the log. Pure, so the
 * core's tests and the admin's use it alike.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_DIMENSION_I860_FAULTS_HPP_
#define PRVSLY_EMULATOR_DIMENSION_I860_FAULTS_HPP_

#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace prvsly::dimension {

/**
 * @brief Why the i860 took a trap other than an external interrupt.
 *
 * Every value but `kNone` raises one of the PSR's trap bits: the first three
 * the instruction trap (IT), the others the instruction access trap (IAT), the
 * data access trap (DAT) and the floating-point trap (FT).
 */
enum class I860Fault : std::uint8_t {
  kNone,                ///< No fault: what a reading names as the last fault before the first; the default.
  kUnknownInstruction,  ///< An instruction the core does not know: `lock`, `unlock` and every opcode its decoder lacks (`unrecog_opcode()`).
  kTrapInstruction,     ///< The `trap` instruction, by which the board's software calls its own kernel.
  kOverflow,            ///< `intovr` found the overflow flag set.
  kInstructionAccess,   ///< An instruction fetch the page tables refused.
  kDataAccess,          ///< A load or store the page tables refused, one not aligned to its size, or one that met the data breakpoint in `db`.
  kFloatingPoint,       ///< A floating-point result or operand the hardware leaves to software.
};

/// How many kinds of fault there are, `kNone` left out: `6`, the size of `I860Faults::counts`.
inline constexpr std::size_t kI860FaultKinds = 6;

/**
 * @brief The faults the i860 has taken since its core was constructed.
 */
struct I860Faults {
  /// How many traps each kind took, at the index `FaultIndex()` gives the kind; all `0` by default.
  std::array<std::uint64_t, kI860FaultKinds> counts{};
  /// The kind of the last fault; `I860Fault::kNone` before the first, the default.
  I860Fault last = I860Fault::kNone;
  /// Where the last fault happened: the address the trap saved in `fir`, the instruction's own for every kind; `0`
  /// before the first, the default.
  std::uint32_t last_address = 0;

  /**
   * @brief Whether two readings hold the same counts and the same last fault.
   * @param other The other reading.
   * @return `true` where every member is equal.
   */
  [[nodiscard]] bool operator==(const I860Faults &other) const = default;
};

/// How many cycles a trap's snapshot names, the trap's own among them (`I860Snapshot::pairs`): `64`, a power of two,
/// so the core's ring of them wraps with a mask.
inline constexpr std::size_t kI860PairHistory = 64;
static_assert(std::has_single_bit(kI860PairHistory), "the ring of pairs wraps with a mask");

/// The i860's integer registers: `32`, `r0` to `r31`.
inline constexpr std::size_t kI860Registers = 32;

/// The i860's floating-point registers: `32`, `f0` to `f31`, of which `f0` and `f1` always read `0`.
inline constexpr std::size_t kI860FloatRegisters = 32;

/**
 * @brief Which instruction last wrote a floating-point register, and when.
 */
struct I860FloatWrite {
  /// The address of the instruction that wrote it, a delay slot's own where it was one, and for a write between two
  /// pairs, such as `NdI860::Reset()`'s, the PC then; `0` by default.
  std::uint32_t address = 0;
  /// The core's count of executed pairs during the write (`NdI860::CyclesRun()`), from `1` for the first pair; `0` by
  /// default and for a write before the first pair, such as that of the reset that constructing the core does, which
  /// clears `f2` to `f31`.
  std::uint64_t cycle = 0;
};

/**
 * @brief How the core began one cycle: where, and the aligned instruction pair it fetched there.
 */
struct I860Pair {
  /// The PC the cycle began at: the pair's even address, or the address four above it where the cycle began with the
  /// pair's high instruction; `0` by default.
  std::uint32_t address = 0;
  /// The instruction at the pair's even address; `0` by default. A fetch that trapped gives `0xffeeffee`, the word the
  /// core reads in place of a pair it may not fetch.
  std::uint32_t low = 0;
  /// The instruction four bytes above it; `0` by default, and `0xffeeffee` too where the fetch trapped.
  std::uint32_t high = 0;
};

/**
 * @brief The i860 as a trap for an instruction access fault or an unknown instruction found it, for the log.
 *
 * The cycles before the trap say which instruction led there, and the registers what it worked with. What last wrote
 * each floating-point register says where a value kept there came from, however long before. The core takes one for
 * such a trap while none waits to be read (`NdI860::TakeSnapshot()`).
 */
struct I860Snapshot {
  I860Fault fault = I860Fault::kNone;  ///< The kind of the fault: `I860Fault::kInstructionAccess` or `I860Fault::kUnknownInstruction`; `kNone` by default.
  std::uint32_t fir = 0;               ///< The address the trap saved in `fir`, the instruction's own; `0` by default.
  std::uint32_t psr = 0;               ///< `psr` before the trap changed its modes, its trap bits set; `0` by default.
  std::uint32_t epsr = 0;              ///< `epsr`; `0` by default.
  std::uint32_t dirbase = 0;           ///< `dirbase`; `0` by default.
  /// The core's count of executed pairs at the trap (`NdI860::CyclesRun()`), the trap's own pair counted, against which
  /// `float_writes` says how long before a write was; `0` by default.
  std::uint64_t cycle = 0;
  std::array<std::uint32_t, kI860Registers> registers{};  ///< `r0` to `r31`, each at its number; all `0` by default.
  std::array<std::uint32_t, kI860FloatRegisters> float_registers{};  ///< The bits of `f0` to `f31`, each at its number; all `0` by default.
  std::array<I860FloatWrite, kI860FloatRegisters> float_writes{};    ///< What last wrote each of `f0` to `f31`, at its number; all empty by default, and always for `f0` and `f1`.
  /// The last `kI860PairHistory` cycles, the oldest first and the trap's own last; all empty by default, and empty
  /// where the core had run fewer cycles.
  std::array<I860Pair, kI860PairHistory> pairs{};
};

/**
 * @brief Where `I860Faults::counts` keeps a kind's count.
 * @param fault The kind; not `I860Fault::kNone`, which has no count.
 * @return The index, from `0` to `kI860FaultKinds - 1`, one below the kind's value.
 */
[[nodiscard]] constexpr std::size_t FaultIndex(I860Fault fault) { return static_cast<std::size_t>(fault) - 1; }

/**
 * @brief The kind a count of `I860Faults::counts` belongs to.
 * @param index The count's index, from `0` to `kI860FaultKinds - 1`.
 * @return The kind, one above the index's value.
 */
[[nodiscard]] constexpr I860Fault FaultAt(std::size_t index) { return static_cast<I860Fault>(index + 1); }

/**
 * @brief The name a kind has in the admin's run state.
 * @param fault The kind.
 * @return `unknown_instruction`, `trap_instruction`, `overflow`, `instruction_access`, `data_access` or
 *         `floating_point`; an empty view for `I860Fault::kNone`, which the run state writes as `null` instead, and for
 *         a value outside the enumeration.
 */
[[nodiscard]] constexpr std::string_view FaultName(I860Fault fault) {
  switch (fault) {
    case I860Fault::kNone:
      break;
    case I860Fault::kUnknownInstruction:
      return "unknown_instruction";
    case I860Fault::kTrapInstruction:
      return "trap_instruction";
    case I860Fault::kOverflow:
      return "overflow";
    case I860Fault::kInstructionAccess:
      return "instruction_access";
    case I860Fault::kDataAccess:
      return "data_access";
    case I860Fault::kFloatingPoint:
      return "floating_point";
  }
  return {};
}

}  // namespace prvsly::dimension

#endif  // PRVSLY_EMULATOR_DIMENSION_I860_FAULTS_HPP_
