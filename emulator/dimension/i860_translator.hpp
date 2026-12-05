/**
 * @file i860_translator.hpp
 * @brief Runs the i860's hot plain and dual pairs as AArch64 code translated from them, cycle by cycle as the
 *        interpreter does.
 *
 * A block is a run of cycles along the fall-through path from an entry PC, low or high, of at most
 * `kMostBlockCycles`. Each of its cycles is a plain or dual pair the instruction cache holds
 * (`NdI860::StepPair<true>()`), from the entry's slot to the pair's end or to the first branch. A block ends after a
 * cycle with an instruction that leaves the fall-through path through its handler (`br`, `call`, `bri`, `bc.t`,
 * `bnc.t`, `bla`, `trap`, the core escape and every unknown opcode) or writes a control register (`st.c`), and before
 * the first pair that is not in the cache or that only the general form runs (`NdI860::PairKind::kGeneral`). A block
 * that ends before a pair the cache did not hold is translated again once the cache holds it (`Block::cut`), so it
 * grows along its path.
 *
 * A block that holds a dual pair, or that is translated while the dual-instruction mode is on or asked for, follows
 * the mode as `StepPair<true>()` does: it notes the request of a cycle's low instruction (`MarkDualInstruction()`),
 * moves the mode on at each pair boundary (`DimSwitch()`), clears the condition code a compare kept for its pair
 * (`m_DimCcValid`) at each cycle's start, and lets an integer instruction or `bc` and `bnc` after such a compare in
 * the same pair use it as their handlers do. A block of plain pairs alone leaves all of that out, and runs only while
 * the mode is off with no instruction asking for it.
 *
 * Each cycle does what `StepPair<true>()` does: it stops the block where the batch has no cycle left and the batch
 * end does not go on (`NdI860::RunBatches()`), counts itself in
 * `m_CyclesRun`, writes its entry in `m_PairHistory` and executes its instructions. The integer instructions the
 * NeXTdimension ROM's memory test runs most (`addu`, `subu`, `subs`, `shl`, `and`, `or`, `orh`, with and without a
 * constant) and its branches that take no delay slot (`bte`, `btne`, `bc`, `bnc`) are translated inline, and so are
 * `fiadd` and `fisub`, the floating-point instructions NeXTSTEP runs most outside the dual-instruction mode, in `.ss`
 * and `.dd`, scalar and pipelined, where every register lies whole in the register file. Every other instruction, the
 * other floating-point ones without their D bit among them, calls the handler of its decoded pair, the function the
 * interpreter calls. A set trap or branch after a call ends the cycle in `NdI860::TranslatedCycleEnds()`, as
 * `StepPair()` ends it, and the block returns. A branch to a cycle of the same block continues there, so a loop runs
 * within its block until the batch's cycles are used up. In the cycle that ends a block, a taken branch leaves it as
 * the fall-through path does, since the other instruction may have set PSR.KNF or PSR.IM.
 *
 * A block covers the run of instruction cache entries from its entry's to its last cycle's, at most
 * `kMostBlockCycles`, and keeps for each of them the address and the pair it was translated from. It stays valid while
 * each of those entries holds that pair or none at that address, and it runs a cycle only where the entry holds it:
 * each cycle in another entry than the block's first looks at the entry's address first and leaves the block where the
 * entry holds no pair there, so the interpreter fetches it as the i860 does. An emptied cache (ITI, reset) therefore
 * drops nothing, and neither does a refill with a pair of another address, so blocks of code at addresses that share
 * entries live side by side. A refill with another pair at a block's address (`Refilled()`) drops that block, and a
 * full code memory drops all blocks. A block that calls a handler looks after each cycle whether a block was
 * dropped. A store over code drops nothing, as the interpreter also runs what the cache holds until ITI, and a refill
 * after ITI brings the new words.
 *
 * The lists a translation works in, the emitter's among them, belong to the translator and keep their storage from one
 * translation to the next, so translating allocates nothing once they have grown to the largest block.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_DIMENSION_I860_TRANSLATOR_HPP_
#define PRVSLY_EMULATOR_DIMENSION_I860_TRANSLATOR_HPP_

#include "emulator/dimension/a64_emitter.hpp"
#include "emulator/dimension/code_memory.hpp"
#include "emulator/dimension/i860.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>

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
  I860Translator();
  ~I860Translator();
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
   * cache and plain or dual, PSR.KNF clear, the external interrupt low or PSR.IM clear, and
   * `m_PairsRecorded` below `m_BatchEnd`. A block of plain pairs alone runs nothing while the dual-instruction mode is
   * on or asked for (`Block::dual`). Only the cycle that ends a block
   * can set PSR.KNF or PSR.IM, so both hold for every cycle of the block, and the caller takes the interrupt after it
   * (`NdI860::TakeExternalInterrupt()`).
   *
   * The block runs until `m_BatchEnd`. Where it reaches a batch end after an effect (`m_BatchStartEffects` below
   * `m_Effects`) and before `m_RoundEnd`, it moves the batch on as `NdI860::RunBatches()` does and goes on.
   *
   * @param core The core.
   * @return `true` where a block ran one cycle or more; `false` where none ran, and then the caller runs the cycle.
   */
  bool Run(NdI860 &core);

  /**
   * @brief Hears that an instruction cache entry was filled anew, and drops the blocks that cover it where it now holds
   *        another pair at the address they were translated from.
   *
   * A pair of another address leaves the blocks in place, as they leave themselves before a cycle in an entry that
   * holds no pair at their address. An entry no block covers returns at once. Every other notes the pair of each
   * address its blocks cover it from (`m_CheckedAddresses`), so a refill with the pair noted for the address looks at
   * no block.
   *
   * @param vaddr The address of the pair it holds now, aligned to a pair, which names the entry
   *        (`NdI860::InstructionCacheIndex()`).
   * @param pair The pair, its instruction at `vaddr` in the low 32 bits.
   */
  void Refilled(std::uint32_t vaddr, std::uint64_t pair);

  /** @brief How many blocks have been translated since construction. @return The count, from `0` up; a test reads it. */
  [[nodiscard]] std::uint64_t Translated() const { return m_Translated; }

private:
  /// How many entries the instruction cache holds, by which a block's run of entries wraps: `512`.
  static constexpr std::size_t kCacheEntries = NdI860::kInstructionCacheEntries;
  /// How many entries a block can begin at for each instruction cache entry: `2`, its low and its high slot.
  static constexpr std::size_t kSlotsPerEntry = 2;
  /// How many entries a block can begin at: `kSlotsPerEntry` for each instruction cache entry.
  static constexpr std::size_t kEntries = kCacheEntries * kSlotsPerEntry;
  /// How many blocks can begin at one entry, each at another address: `4`, so code at addresses that share instruction
  /// cache entries keeps a block for each of them.
  static constexpr std::size_t kWays = 4;
  /// How many blocks there can be: `kWays` at each entry. A block's place is its entry times `kWays` plus its way.
  static constexpr std::size_t kPlaces = kEntries * kWays;
  /// The place `Find()` and `Translate()` give where there is no block: `kPlaces`, past the last.
  static constexpr std::size_t kNoPlace = kPlaces;
  static_assert(kMostBlockCycles * kSlotsPerEntry * kWays <= UINT16_MAX, "an entry's count of the blocks that cover it fits in 16 bits");
  /// How many addresses each instruction cache entry notes the last pair of (`m_CheckedAddresses`): `16`, as Boink fills entries
  /// from more code than `kWays` addresses, and each refill from an address without a note looks at every block that
  /// can cover the entry.
  static constexpr std::size_t kCheckedAddresses = 16;
  /// The heat of an entry that could not be translated, so none is tried there again until `Drop()`: `255`.
  static constexpr std::uint8_t kNeverTranslated = 0xFF;

  /** @brief A block's entry: its code and the instruction cache entries it covers; `m_BlockPcs` holds the PC it begins at. */
  struct Block {
    std::uint32_t address = 0;                      ///< The address of the pair in its first entry, from which each further entry's lies one pair higher; of meaning only while `entries` is above `0`.
    std::uint32_t *code = nullptr;                  ///< The block's first word in the code memory; `nullptr` while there is none.
    std::uint8_t entries = 0;                       ///< How many entries it covers from its entry PC's on, wrapping past the last to the first: `1` to `kMostBlockCycles`; `0` while there is none.
    bool dual = false;                              ///< Whether its code follows the dual-instruction mode, as it holds a dual pair or was translated while the mode was on or asked for; `false` while there is none.
    std::uint32_t cut = NdI860::kNoInstructionPair;  ///< The address of the pair its path went on to that the instruction cache did not hold as it was translated, so the block ends before it; `NdI860::kNoInstructionPair` where it ends for another reason, and while there is none.
  };

  /**
   * @brief An array of `kNoInstructionPair`, which no PC and no pair's address is.
   * @tparam kCount How many elements it has.
   * @return The array.
   */
  template <std::size_t kCount>
  static constexpr std::array<std::uint32_t, kCount> NoAddresses() {
    std::array<std::uint32_t, kCount> addresses{};
    addresses.fill(NdI860::kNoInstructionPair);
    return addresses;
  }

  /** @brief A row of `NoAddresses()` for each instruction cache entry. @return The rows. */
  static constexpr std::array<std::array<std::uint32_t, kCheckedAddresses>, kCacheEntries> NoAddressRows() {
    std::array<std::array<std::uint32_t, kCheckedAddresses>, kCacheEntries> rows{};
    rows.fill(NoAddresses<kCheckedAddresses>());
    return rows;
  }

  /** @brief The lists a translation works in, kept from one translation to the next (`i860_translator.cpp`). */
  struct Workspace;

  /** @brief Drops every block, as the code memory is full. It is written again only at the next translation. */
  void Drop();

  /**
   * @brief Drops the blocks that cover an address's instruction cache entry from a pair at that address other than the
   *        one the entry holds now, and only those, looking at each block that can cover the entry.
   *
   * @param vaddr The address, aligned to a pair, which names the entry (`NdI860::InstructionCacheIndex()`).
   * @param pair The pair the entry holds now, its instruction at `vaddr` in the low 32 bits.
   */
  void DropStale(std::uint32_t vaddr, std::uint64_t pair);

  /**
   * @brief The note of an address in its instruction cache entry's notes (`m_CheckedAddresses`).
   * @param vaddr The address, aligned to a pair, which names the entry (`NdI860::InstructionCacheIndex()`).
   * @return The note, `0` to `kCheckedAddresses - 1`; `kCheckedAddresses` where the entry notes no pair for it.
   */
  [[nodiscard]] std::size_t NoteOf(std::uint32_t vaddr) const;

  /**
   * @brief Notes the pair an address's instruction cache entry holds for it: in the address's note, or else in the note
   *        whose turn it is (`m_NextChecked`), which then forgets its address.
   * @param vaddr The address, aligned to a pair, which names the entry (`NdI860::InstructionCacheIndex()`).
   * @param pair The pair, its instruction at `vaddr` in the low 32 bits.
   */
  void Note(std::uint32_t vaddr, std::uint64_t pair);

  /** @brief Drops the block at a place, if there is one, and lets its entry translate again. @param place The place (`kPlaces`). */
  void DropBlock(std::size_t place);

  /**
   * @brief Finds the block that begins at a PC, among the ways of the PC's entry (`KeyOf()`).
   * @param pc The PC.
   * @return The block's place, or `kNoPlace` where none begins there.
   */
  [[nodiscard]] std::size_t Find(std::uint32_t pc) const;

  /**
   * @brief The entry a block that begins at a PC has.
   * @param pc The PC.
   * @return Its instruction cache entry times `kSlotsPerEntry`, plus `1` for a PC in a pair's high slot.
   */
  [[nodiscard]] static std::size_t KeyOf(std::uint32_t pc);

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
   * @brief Translates the block that begins at the core's PC into the code memory and enters it at a place of `key`: an
   *        empty one where there is one, and otherwise each way in turn (`m_NextWay`), whose block it drops.
   * @param core The core.
   * @param key The entry (`index * 2` plus the PC's bit 2).
   * @return The block's place; `kNoPlace` where the code would not fit even into an empty memory.
   */
  std::size_t Translate(NdI860 &core, std::size_t key);

  CodeMemory m_Memory;                                    ///< The code memory, or none.
  std::unique_ptr<Workspace> m_Workspace;                 ///< The lists a translation works in; the constructor makes them, never `nullptr` after.
  std::array<Block, kPlaces> m_Blocks{};                  ///< The block at each place; none at the start and after each `Drop()`.
  std::array<std::uint32_t, kPlaces> m_BlockPcs = NoAddresses<kPlaces>();  ///< The PC the block at each place begins at, side by side for each entry's ways, so `Find()` reads them together; `NdI860::kNoInstructionPair` where there is no block, as at the start and after each `Drop()`.
  std::array<std::uint8_t, kEntries> m_Heat{};            ///< How often a cycle has begun at each entry with no block, up to `kTranslateAfterCycles`, or `kNeverTranslated`; all `0` at the start and after each `Drop()`, and `0` at an entry whose block is dropped.
  std::array<std::uint8_t, kEntries> m_NextWay{};         ///< The way of each entry whose block `Translate()` replaces next where every way holds one, `0` to `kWays - 1`; all `0` at the start and after each `Drop()`.
  std::array<std::uint16_t, kCacheEntries> m_Covers{};    ///< How many blocks cover each instruction cache entry, `0` to `kSlotsPerEntry * kWays * kMostBlockCycles`; all `0` at the start and after each `Drop()`.
  std::array<std::array<std::uint32_t, kCheckedAddresses>, kCacheEntries> m_CheckedAddresses = NoAddressRows();  ///< For each instruction cache entry, up to `kCheckedAddresses` addresses blocks cover it from, side by side so `Refilled()` reads them together; `NdI860::kNoInstructionPair` where there is none, as at the start. Every block that covers the entry from one of them holds the pair noted for it in `m_CheckedPairs` there: `Translate()` notes the pair of each entry a block covers, and a refill with another pair drops the others (`DropStale()`) as it notes it. A refill while no block covers the entry leaves its notes as they are, which then hold for no block.
  std::array<std::array<std::uint64_t, kCheckedAddresses>, kCacheEntries> m_CheckedPairs{};  ///< The pair each address in `m_CheckedAddresses` was last filled with, its instruction at the address in the low 32 bits; of meaning only where there is an address; all `0` at the start.
  std::array<std::uint8_t, kCacheEntries> m_NextChecked{};  ///< The note of each entry that `Note()` replaces next where none holds the address, `0` to `kCheckedAddresses - 1`; all `0` at the start.
  std::array<std::array<std::uint64_t, kMostBlockCycles>, kPlaces> m_BlockPairs{};  ///< The pairs each place's block was translated from, one for each instruction cache entry it covers in order, each with its instruction at the lower address in the low 32 bits; of meaning only for the block's `entries`; all `0` at the start.
  std::size_t m_Used = 0;                                 ///< The words of the code memory in use; `0` at the start, and again at the first translation after a `Drop()`. A dropped block's words stay in use until then.
  std::uint8_t m_Dropped = 0;                             ///< `1` after a block was dropped until `Run()` enters the next block, which reads it before each cycle once it has called a handler; `0` at the start.
  std::uint64_t m_Translated = 0;                         ///< How many blocks have been translated; `0` at the start.
};

}  // namespace prvsly::dimension

#endif  // PRVSLY_EMULATOR_DIMENSION_I860_TRANSLATOR_HPP_
