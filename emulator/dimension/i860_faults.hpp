/**
 * @file i860_faults.hpp
 * @brief The traps the NeXTdimension's i860 takes for a fault, counted by their kind.
 *
 * The core counts each trap it takes for something other than an external
 * interrupt (`NdI860::Faults()`), the emulator's thread publishes the counts
 * with the speed's reading (`emulator/previous/machine/state.hpp`), and the
 * admin's run state names them, so a client of `GET /api/test/events` learns
 * the moment the i860 takes one. Pure, so the core's tests and the admin's use
 * it alike.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_DIMENSION_I860_FAULTS_HPP_
#define PRVSLY_EMULATOR_DIMENSION_I860_FAULTS_HPP_

#include <array>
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
