/**
 * @file i860_translator.hpp
 * @brief Runs the i860's hot plain pairs as AArch64 code translated from them, cycle by cycle as the interpreter does.
 *
 * A block is a run of cycles along the fall-through path from an entry PC, low or high, of at most
 * `kMostBlockCycles`. Each of its cycles is a plain pair the instruction cache holds (`NdI860::StepPair<true>()`),
 * from the entry's slot to the pair's end or to the first branch. A block ends after a cycle with an instruction that
 * leaves the fall-through path through its handler (`br`, `call`, `bri`, `bc.t`, `bnc.t`, `bla`, `trap`, the core
 * escape and every unknown opcode) or writes a control register (`st.c`), and before the first pair that is not in
 * the cache or not plain.
 *
 * Each cycle does what `StepPair<true>()` does: it stops the block where the batch has no cycle left and the batch
 * end does not go on (`NdI860::RunBatches()`), counts itself in
 * `m_CyclesRun`, writes its entry in `m_PairHistory` and executes its instructions. The integer instructions the
 * NeXTdimension ROM's memory test runs most (`addu`, `subu`, `subs`, `shl`, `and`, `or`, `orh`, with and without a
 * constant) and its branches that take no delay slot (`bte`, `btne`, `bc`, `bnc`) are translated inline. Every other
 * instruction calls the handler of its decoded pair, the function the interpreter calls. A set trap or branch after a
 * call ends the cycle in `NdI860::TranslatedCycleEnds()`, as `StepPair()` ends it, and the block returns. A branch to a
 * cycle of the same block continues there, so a loop runs within its block until the batch's cycles are used up.
 *
 * Blocks stay valid while the instruction cache entries they cover do. A refill of a covered entry (`Refilled()`) and
 * every emptying of the cache (`Drop()`) drop all blocks, and a block that calls a handler looks after each cycle
 * whether that happened. A store over code drops nothing, as the interpreter also runs what the cache holds until ITI.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_DIMENSION_I860_TRANSLATOR_HPP_
#define PRVSLY_EMULATOR_DIMENSION_I860_TRANSLATOR_HPP_

#include "emulator/dimension/a64_emitter.hpp"
#include "emulator/dimension/code_memory.hpp"
#include "emulator/dimension/i860.hpp"

#include <array>
#include <bitset>
#include <cstddef>
#include <cstdint>

namespace prvsly::dimension {

/// How often a cycle must begin at an entry before a block is translated there: `8`, so code that runs once runs on
/// the interpreter.
inline constexpr std::uint8_t kTranslateAfterCycles = 8;
/// The most cycles a block holds: `32`, two batches of the runner, enough for each loop of the ROM's memory test.
inline constexpr std::size_t kMostBlockCycles = 32;

/** @brief The i860's blocks of translated code, their code memory and when they are made and dropped. */
class I860Translator {
public:
  /** @brief A translator with no block, which takes its code memory where the system offers it (`CodeMemory`). */
  I860Translator() = default;
  ~I860Translator() = default;
  I860Translator(const I860Translator &) = delete;
  I860Translator &operator=(const I860Translator &) = delete;
  I860Translator(I860Translator &&) = delete;
  I860Translator &operator=(I860Translator &&) = delete;

  /** @brief Whether blocks can run here. @return `true` where there is code memory (`CodeMemory::Available()`); `false` elsewhere, and `Run()` then runs nothing. */
  [[nodiscard]] bool Available() const { return m_Memory.Available(); }

  /**
   * @brief Runs the block that begins at the core's PC, and translates one where a cycle has begun there often enough.
   *
   * The caller has found what `NdI860::StepPair<true>()` needs for the cycle at the PC: its pair in the instruction
   * cache at `index` and plain, the dual-instruction mode off with no instruction asking for it, and the external
   * interrupt low for every batch of the call, and `m_PairsRecorded` below `m_BatchEnd`.
   *
   * The block runs until `m_BatchEnd`. Where it reaches a batch end after an effect (`m_BatchStartEffects` below
   * `m_Effects`) and before `m_RoundEnd`, it moves the batch on as `NdI860::RunBatches()` does and goes on.
   *
   * @param core The core.
   * @param index The PC's instruction cache entry.
   * @return `true` where a block ran one cycle or more; `false` where none ran, and then the caller runs the cycle.
   */
  bool Run(NdI860 &core, std::size_t index);

  /** @brief Drops every block: the instruction cache was emptied. The code memory is written again only at the next translation. */
  void Drop();

  /** @brief Hears that an instruction cache entry was filled anew, and drops every block where one covers it. @param index The entry. */
  void Refilled(std::size_t index) {
    if (m_Covered.test(index)) {
      Drop();
    }
  }

  /** @brief How many blocks have been translated since construction. @return The count, from `0` up; a test reads it. */
  [[nodiscard]] std::uint64_t Translated() const { return m_Translated; }

private:
  /// How many entries a block can begin at: two for each instruction cache entry, its low and its high slot.
  static constexpr std::size_t kEntries = NdI860::kInstructionCacheEntries * 2;
  /// The heat of an entry that could not be translated, so none is tried there again until `Drop()`: `255`.
  static constexpr std::uint8_t kNeverTranslated = 0xFF;

  /** @brief A block's entry: the PC it begins at and its code. */
  struct Block {
    std::uint32_t pc = NdI860::kNoInstructionPair;  ///< The entry PC; `NdI860::kNoInstructionPair` while there is none.
    std::uint32_t *code = nullptr;                  ///< The block's first word in the code memory; `nullptr` while there is none.
  };

  /**
   * @brief What a block's code loads into `x19` to `x28` as it begins, one double word for each in that order.
   *
   * The code keeps each in its register to the end.
   */
  struct Context {
    NdI860 *core = nullptr;                ///< `x19`: the core, passed to every handler.
    std::uint32_t *fields = nullptr;       ///< `x20`: `m_iregs`, from which the registers, `m_pc` and the flow flags lie at small offsets.
    I860Pair *history = nullptr;           ///< `x21`: `m_PairHistory`.
    std::uint64_t cycles_offset = 0;       ///< `x22`: `m_CyclesRun - m_PairsRecorded` at the start, which both advance alike.
    std::uint32_t *raised_faults = nullptr;  ///< `x23`: `m_RaisedFaults`.
    std::uint64_t limit = 0;               ///< `x24`: `m_BatchEnd`, the value of `m_PairsRecorded` at which the batch has no cycle left; a batch end that goes on moves it.
    std::uint64_t pairs = 0;               ///< `x25`: `m_PairsRecorded`, which the code counts in the register and stores before each call and at the end.
    const std::uint8_t *dropped = nullptr;  ///< `x26`: `m_Dropped`.
    std::size_t *pairs_recorded = nullptr;  ///< `x27`: `m_PairsRecorded`.
    void *cycles_run = nullptr;            ///< `x28`: `m_CyclesRun`, written as a plain double word as only this thread writes it.
  };

  /**
   * @brief Translates the block that begins at the core's PC into the code memory and enters it at `key`.
   * @param core The core.
   * @param key The entry (`index * 2` plus the PC's bit 2).
   * @return `true` where it did; `false` where the code would not fit even into an empty memory.
   */
  bool Translate(NdI860 &core, std::size_t key);

  CodeMemory m_Memory;                                    ///< The code memory, or none.
  std::array<Block, kEntries> m_Blocks{};                 ///< The block at each entry; none at the start and after each `Drop()`.
  std::array<std::uint8_t, kEntries> m_Heat{};            ///< How often a cycle has begun at each entry with no block, up to `kTranslateAfterCycles`, or `kNeverTranslated`; all `0` at the start and after each `Drop()`.
  std::bitset<NdI860::kInstructionCacheEntries> m_Covered;  ///< The instruction cache entries a block covers; none at the start and after each `Drop()`.
  std::size_t m_Used = 0;                                 ///< The words of the code memory in use; `0` at the start, and again at the first translation after a `Drop()`.
  std::uint8_t m_Dropped = 0;                             ///< `1` after a `Drop()` until `Run()` enters the next block, which reads it before each cycle once it has called a handler; `0` at the start.
  std::uint64_t m_Translated = 0;                         ///< How many blocks have been translated; `0` at the start.
};

}  // namespace prvsly::dimension

#endif  // PRVSLY_EMULATOR_DIMENSION_I860_TRANSLATOR_HPP_
