/**
 * @file i860.hpp
 * @brief The standalone i860XR core used by the NeXTdimension board.
 *
 * The instruction decoder comes from MAME's BSD-3-Clause core. This adapter
 * owns the board-facing bus, reset state, interrupt levels and synchronous
 * execution. It does not use MAME's device runtime or Previous's i860 sources.
 * The core reads and writes the pages of RAM and of video memory the bus
 * offers in place (`NdI860::Bus::PlainPage()`, `NdI860::Bus::VideoPage()`)
 * without a call, and reaches everything else through the bus's calls.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_DIMENSION_I860_HPP_
#define PRVSLY_EMULATOR_DIMENSION_I860_HPP_

#include "emulator/dimension/i860_faults.hpp"
#include "emulator/dimension/i860_fingerprint.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

namespace prvsly::dimension {

/** @brief The i860 control registers, in their instruction encoding order. */
enum class Control : std::uint8_t {
  Fir = 0,
  Psr = 1,
  Dirbase = 2,
  Db = 3,
  Fsr = 4,
  Epsr = 5,
};

/** @brief The dual-instruction mode's execution state, not its saved PSR bits. */
enum class DualMode : std::uint8_t {
  None,
  Temp,
  Full,
};

/**
 * @brief How the bytes of a page the core reads and writes in place lie in the page's host memory.
 *
 * The core keeps it with each page of its translation cache and puts its loads and stores in place together by it.
 */
enum class PageLayout : std::uint8_t {
  Plain,  ///< As the board's RAM lies, which `NdI860::Bus::PlainPage()` promises: each byte at its own offset.
  Video,  ///< As the board's video memory lies, which `NdI860::Bus::VideoPage()` promises: the bytes at a 32-bit word's offsets 0 and 2 swapped.
};

/** @brief A synchronous i860XR with a NeXTdimension bus. */
class NdI860 {
public:
  /** @brief The board's physical memory and CS8 ROM access. */
  class Bus {
  public:
    Bus() = default;
    virtual ~Bus() = default;
    Bus(const Bus &) = delete;
    Bus &operator=(const Bus &) = delete;
    Bus(Bus &&) = delete;
    Bus &operator=(Bus &&) = delete;

    /** @brief Reads one data byte. @param address Physical address. @param big_endian Whether EPSR.BE is active. @return The byte. */
    virtual std::uint8_t Read8(std::uint32_t address, bool big_endian) = 0;
    /** @brief Reads one 16-bit data word. @param address Physical address. @param big_endian Whether EPSR.BE is active. @return The word. */
    virtual std::uint16_t Read16(std::uint32_t address, bool big_endian) = 0;
    /** @brief Reads one 32-bit data word. @param address Physical address. @param big_endian Whether EPSR.BE is active. @return The word. */
    virtual std::uint32_t Read32(std::uint32_t address, bool big_endian) = 0;
    /** @brief Reads one 64-bit data word. @param address Physical address. @param big_endian Whether EPSR.BE is active. @return Its two words in board callback order. */
    virtual std::array<std::uint32_t, 2> Read64(std::uint32_t address, bool big_endian) = 0;
    /** @brief Reads one 128-bit data word. @param address Physical address. @param big_endian Whether EPSR.BE is active. @return Its four words in board callback order. */
    virtual std::array<std::uint32_t, 4> Read128(std::uint32_t address, bool big_endian) = 0;

    /** @brief Writes one data byte. @param address Physical address. @param value The byte. @param big_endian Whether EPSR.BE is active. */
    virtual void Write8(std::uint32_t address, std::uint8_t value, bool big_endian) = 0;
    /** @brief Writes one 16-bit data word. @param address Physical address. @param value The word. @param big_endian Whether EPSR.BE is active. */
    virtual void Write16(std::uint32_t address, std::uint16_t value, bool big_endian) = 0;
    /** @brief Writes one 32-bit data word. @param address Physical address. @param value The word. @param big_endian Whether EPSR.BE is active. */
    virtual void Write32(std::uint32_t address, std::uint32_t value, bool big_endian) = 0;
    /** @brief Writes one 64-bit data word. @param address Physical address. @param value Its two words in board callback order. @param big_endian Whether EPSR.BE is active. */
    virtual void Write64(std::uint32_t address, const std::array<std::uint32_t, 2> &value, bool big_endian) = 0;
    /** @brief Writes one 128-bit data word. @param address Physical address. @param value Its four words in board callback order. @param big_endian Whether EPSR.BE is active. */
    virtual void Write128(std::uint32_t address, const std::array<std::uint32_t, 4> &value, bool big_endian) = 0;

    /** @brief Reads one instruction word through CS8. @param address Physical address. @return The word in instruction order. */
    virtual std::uint32_t ReadCs8(std::uint32_t address) = 0;

    /**
     * @brief Gives the host memory of one 4 KiB page of plain RAM, which the core then reads and writes without a call.
     *
     * A bus offers a page only where an access does nothing but move bytes, and where those bytes lie as the board's
     * RAM does: big-endian, so `Read8()`, `Read16()` and `Read32()` with `big_endian` set give the bytes at the
     * address, most significant first, and without it the bytes at the address with its low three bits flipped for a
     * byte, its bits 1 and 2 for a 16-bit word and its bit 2 for a 32-bit word. `Read64()` and `Read128()` give 32-bit
     * words in the order their own comments name, and the writes mirror the reads. A bus that offers no page answers
     * every access through its calls, which is the default.
     *
     * @param address A physical address in the page.
     * @return The page's first byte, valid as long as the bus, or `nullptr` where the page is no plain RAM: a device, a
     *         ROM, video memory (`VideoPage()`), or nothing at all.
     */
    virtual std::uint8_t *PlainPage(std::uint32_t address) {
      static_cast<void>(address);
      return nullptr;
    }

    /**
     * @brief Gives the host memory of one 4 KiB page of video memory, which the core then reads and writes without a call.
     *
     * A bus offers a page only where an access does nothing but move bytes, and for a store mark them afterwards
     * (`VideoStored()`), and where those bytes lie as the board's video memory does in Previous (`ND_VRAM` in its
     * `src/dimension/nd_mem.cpp`). The byte `Read8()` with `big_endian` set gives at an address lies at the address's
     * offset in the page where that offset is odd, and at the offset with its bit 1 flipped where it is even. So the bytes
     * at an aligned 32-bit word's offsets 0 and 2 are swapped, and the host's little-endian word there is the bus's word
     * rotated right by eight bits. Every access of another width or byte order is put together from those bytes as
     * `PlainPage()` says for RAM. A bus that offers no page answers every access through its calls, which is the default.
     *
     * The core asks only for a page that `PlainPage()` did not offer.
     *
     * @param address A physical address in the page.
     * @return The page's first byte, valid as long as the bus, or `nullptr` where the page is no such video memory.
     */
    virtual std::uint8_t *VideoPage(std::uint32_t address) {
      static_cast<void>(address);
      return nullptr;
    }

    /**
     * @brief Hears of a store the core made in place to a page `VideoPage()` gave, after the store.
     *
     * A bus whose video memory is shown marks what changed here, as its own store calls do. The core calls it only for a
     * page `VideoPage()` gave, so a bus that offers no such page is never called.
     *
     * @param address The physical address of the first byte the store wrote, as `Read8()` with `big_endian` set reaches
     *        it: the store's own address where the data is big-endian or the store has 8 or 16 bytes, and otherwise the
     *        address with the bits flipped that `Write8()`, `Write16()` and `Write32()` flip for little-endian data.
     * @param bytes How many bytes from there the store wrote: `1`, `2`, `4`, `8` or `16`. A pixel store (`pst.d`) names
     *        its eight bytes, whichever of them its pixel mask lets through.
     */
    virtual void VideoStored(std::uint32_t address, std::uint32_t bytes) = 0;
  };

  /**
   * @brief Constructs and resets a core.
   * @param bus The board's memory; it outlives the core.
   */
  explicit NdI860(Bus &bus);

  /** @brief Restores the reset state, including CS8 execution. */
  void Reset();

  /** @brief Executes one aligned 64-bit instruction pair, including trap and interrupt handling. */
  void RunCycle();

  /** @brief Changes the external interrupt level. @param active Whether INT is asserted. */
  void SetExternalInterrupt(bool active);

  /** @brief Stops or resumes instruction execution. @param paused Whether execution is paused. */
  void Pause(bool paused) { m_Halted.store(paused, std::memory_order_relaxed); }

  /** @brief Whether execution is paused; any thread may ask while another runs the core. @return `true` while paused. */
  [[nodiscard]] bool IsHalted() const { return m_Halted.load(std::memory_order_relaxed); }

  /**
   * @brief The traps the core has taken for a fault since it was constructed, by their kind, and the last of them.
   *
   * A trap counts where an instruction raised it, under each kind it raised. One the external interrupt alone raised
   * does not count, and neither does a floating-point exception while `fsr`'s trap enable (FTE) is clear, since it
   * raises no trap. `Reset()` keeps the counts. Any thread may read them while another runs the core; each
   * member is read on its own, so a reading taken meanwhile may hold a fault's count before its address.
   *
   * @return The counts and the last fault.
   */
  [[nodiscard]] I860Faults Faults() const;

  /**
   * @brief Takes the snapshot of the last trap for an instruction access fault or an unknown instruction, if one waits.
   *
   * The core takes a snapshot for such a trap while none waits, and keeps the one that waits until it is taken, so
   * the first of several such traps in a row is the one read. Another thread may take it while one runs the core:
   * the core writes a snapshot only while none waits, and publishes it whole before it says that one does.
   *
   * @return The snapshot, which then no longer waits, or none where none waits.
   */
  [[nodiscard]] std::optional<I860Snapshot> TakeSnapshot();

  /** @brief The current program counter. @return The PC. */
  [[nodiscard]] std::uint32_t Pc() const { return m_pc; }

  /**
   * @brief How many instruction pairs the core has executed since it was constructed.
   *
   * `RunCycle()` counts each pair it executes. A paused core executes none, and `Reset()` keeps the count. Any thread
   * may read it while another runs the core.
   *
   * @return The count, from `0` up.
   */
  [[nodiscard]] std::uint64_t CyclesRun() const { return m_CyclesRun.load(std::memory_order_relaxed); }

  /**
   * @brief How often the core has done something whose result `Fingerprint()` does not show.
   *
   * While the count stands still, the core has changed nothing but what `Fingerprint()` covers. It counts:
   * - every store to memory;
   * - every load through the bus from anything but memory the bus offers in place (`Bus::PlainPage()`,
   *   `Bus::VideoPage()`), as a device may change with the read and answer differently the next time;
   * - every instruction pair fetched through the bus and every walk of the page tables, which fill the core's
   *   caches, and a walk also sets the accessed bits of the tables;
   * - every `st.c`, the instruction that writes a control register;
   * - every floating-point and graphics instruction, every floating-point load and every `ixfr`, which change the
   *   floating-point registers, the pipelines or `fsr`;
   * - every trap taken, an external interrupt's among them. `lock`, `unlock` and every other instruction the decoder
   *   does not know take the instruction trap, so they count here;
   * - every `Reset()`, and every write from outside that reaches more than the integer registers (`WriteControl()`,
   *   `WriteFloat32Bits()` and `WriteFloat64Bits()`).
   *
   * Only the thread that runs the core reads it.
   *
   * @return The count, which only grows. It is `1` once the core is constructed, as constructing it resets it.
   */
  [[nodiscard]] std::uint64_t Effects() const { return m_Effects; }

  /**
   * @brief The fingerprint of the core: everything in it that changes while `Effects()` stands still.
   *
   * Two fingerprints that are equal, taken with the same `Effects()` and nothing written from outside in between, say
   * that the i860 is where it was with everything as it was: it goes round a loop that changes nothing, and leaves it
   * only once something outside the core changes what it reads. The fingerprint holds the values themselves, so two
   * are equal exactly where each of these values is.
   *
   * It covers what an instruction changes without counting an effect, and the one line from outside:
   * - the program counter;
   * - the integer registers;
   * - `psr`, of which integer instructions change the condition code, the loop condition code and the shift count,
   *   `bri` the trap bits, U and IM, and a floating-point instruction that KNF skips KNF itself;
   * - `epsr`, whose overflow flag integer instructions change and whose INT bit follows the interrupt line;
   * - `dirbase`, which says what every address means, though only a counted write changes it;
   * - `fir`, and whether the next `ld.c` of it gives the address a trap saved or its own, as `ld.c` changes both;
   * - the dual-instruction mode, and whether an instruction has asked to enter or leave it;
   * - the level of the interrupt line.
   *
   * It leaves out what nothing changes while `Effects()` stands still: the floating-point registers, the pipelines
   * with `KR`, `KI`, `T` and `MERGE`, `fsr` and `db`, memory as the i860 writes it, and the instruction and the
   * translation cache. It leaves out what no cycle reads from the cycle before: the pending trap and its delay slot's
   * address, the marks of a fetch or an access that left its instruction, of a branch that set the program counter
   * and of a floating-point instruction KNF skipped, and the condition code a dual-instruction pair saved, each of
   * which a cycle writes before it reads it. It leaves out the pins and the cycle budget of MAME's device, which
   * nothing reads. And it leaves out what is nothing of the i860's: the counts of cycles, effects and faults, the
   * record of the last cycles and of what last wrote each floating-point register, a fault's snapshot
   * (`TakeSnapshot()`), and whether the core is paused, which whoever runs the core asks by `IsHalted()`.
   *
   * Only the thread that runs the core calls it, between two cycles.
   *
   * @return The fingerprint, each value at its place (`I860Fingerprint`).
   */
  [[nodiscard]] I860Fingerprint Fingerprint() const;

  // MAME's decoder addresses these register files, pipelines, bit positions and decode tables directly.
  // NOLINTBEGIN(cppcoreguidelines-avoid-c-arrays,cppcoreguidelines-avoid-magic-numbers,cppcoreguidelines-pro-bounds-constant-array-index,cppcoreguidelines-pro-type-union-access,cppcoreguidelines-use-default-member-init,cppcoreguidelines-use-enum-class,cert-int09-c)
  /** @brief Reads a control register. @param control The register. @return Its value. */
  [[nodiscard]] std::uint32_t ReadControl(Control control) const { return m_cregs[static_cast<std::size_t>(control)]; }

  /** @brief Writes a control register for setup and tests, which counts as an effect (`Effects()`). Writing `dirbase` empties the translation cache, as a store to it by the i860 does. @param control The register. @param value Its new value. */
  void WriteControl(Control control, std::uint32_t value) {
    CountEffect();
    if (control == Control::Dirbase) {
      SetDirbase(value);
    } else {
      m_cregs[static_cast<std::size_t>(control)] = value;
    }
  }

  /** @brief Reads an integer register. @param index Its number, from 0 to 31. @return Its value. */
  [[nodiscard]] std::uint32_t ReadInteger(std::size_t index) const { return m_iregs[index]; }

  /** @brief Writes an integer register for setup and tests. @param index Its number, from 0 to 31. @param value Its new value. */
  void WriteInteger(std::size_t index, std::uint32_t value) { m_iregs[index] = index == 0 ? 0 : value; }

  /** @brief Reads a single-precision register's bits. @param index Its number, from 0 to 31. @return The bits. */
  [[nodiscard]] std::uint32_t ReadFloat32Bits(std::size_t index) const;

  /** @brief Reads a double-precision register's bits. @param index Its even number, from 0 to 30. @return The bits. */
  [[nodiscard]] std::uint64_t ReadFloat64Bits(std::size_t index) const;

  /** @brief Writes a single-precision register's bits for setup and tests, which counts as an effect (`Effects()`). @param index Its number, from 0 to 31. @param value The bits. */
  void WriteFloat32Bits(std::size_t index, std::uint32_t value);

  /** @brief Writes a double-precision register's bits for setup and tests, which counts as an effect (`Effects()`). @param index Its even number, from 0 to 30. @param value The bits. */
  void WriteFloat64Bits(std::size_t index, std::uint64_t value);

private:
  enum {
    CR_FIR = 0,
    CR_PSR = 1,
    CR_DIRBASE = 2,
    CR_DB = 3,
    CR_FSR = 4,
    CR_EPSR = 5,
    DEC_PIN_BUS_HOLD,
    DEC_PIN_RESET,
  };

  /** @brief MAME's little-endian address-space calls, forwarded to the board. */
  class Program {
  public:
    /** @brief Selects the core whose bus serves these calls. @param core The core. */
    explicit Program(NdI860 &core) : m_pCore(&core) {}

    /** @brief Reads one byte. @param address Its physical address. @return The byte. */
    [[nodiscard]] std::uint8_t read_byte(std::uint32_t address);
    /** @brief Reads one 16-bit word. @param address Its physical address. @return The word. */
    [[nodiscard]] std::uint16_t read_word(std::uint32_t address);
    /** @brief Reads one 32-bit word. @param address Its physical address. @return The word. */
    [[nodiscard]] std::uint32_t read_dword(std::uint32_t address);
    /** @brief Writes one byte. @param address Its physical address. @param value The byte. */
    void write_byte(std::uint32_t address, std::uint8_t value);
    /** @brief Writes one 16-bit word. @param address Its physical address. @param value The word. */
    void write_word(std::uint32_t address, std::uint16_t value);
    /** @brief Writes one 32-bit word. @param address Its physical address. @param value The word. */
    void write_dword(std::uint32_t address, std::uint32_t value);

  private:
    NdI860 *m_pCore;  ///< The core whose bus serves these calls.
  };

  /** @brief Gives a delayed call's return offset. @return The offset in bytes. */
  [[nodiscard]] std::uint32_t DelayReturnOffset() const;
  /** @brief Gives a delayed branch's not-taken offset. @return The offset in bytes. */
  [[nodiscard]] std::uint32_t DelayNotTakenOffset() const;
  /** @brief Clears the decoder's per-cycle flow state. */
  void ClearFlow();
  /** @brief Records whether an instruction requests dual-instruction mode. @param insn The instruction word. */
  void MarkDualInstruction(std::uint32_t insn);
  /** @brief Applies KNF to an instruction. @param insn The instruction word. @return Whether to skip it. */
  [[nodiscard]] bool SkipFloatingInstruction(std::uint32_t insn);
  /** @brief Sets the integer condition code unless DIM saved it. @param value The new condition code. */
  void SetConditionCode(std::uint32_t value);
  /** @brief Invalidates every tagged instruction pair. */
  void InvalidateInstructionCache();

  /// The bits of an address that lie inside its page: `12`, for the i860's 4 KiB pages.
  static constexpr unsigned kPageShift = 12;
  /// The mask of an address's offset inside its page: `0xfff`.
  static constexpr std::uint32_t kPageOffsetMask = (1U << kPageShift) - 1U;
  /// How many pages the translation cache holds: `1024`, direct mapped by the low ten bits of the virtual page number, so 4 MiB of adjoining pages, as much as the board's VRAM, never share an entry.
  static constexpr std::size_t kTranslationEntries = 1024;
  /// An entry's page while it holds no translation: `0xffffffff`, which is no page's address, as a page's low twelve bits are clear.
  static constexpr std::uint32_t kNoTranslation = 0xffffffffU;

  /** @brief A page's host memory, which loads and stores of the page use in place, and how its bytes lie there. */
  struct HostPage {
    std::uint8_t *bytes = nullptr;          ///< The page's first byte; `nullptr` by default and where the bus offers the page in neither layout, so that every access to it is a call.
    PageLayout layout = PageLayout::Plain;  ///< How its bytes lie: `PageLayout::Plain` by default and for RAM (`Bus::PlainPage()`), `PageLayout::Video` for video memory (`Bus::VideoPage()`); of no meaning while `bytes` is `nullptr`.
  };

  /**
   * @brief One virtual page's translation, as a walk of the page tables gave it.
   *
   * `get_address_translation()` answers from an entry only what a walk has already answered for the same page and the
   * same kind of access (`TranslationKind()`) since the cache was last emptied. Such an answer is the walk's: the same
   * physical address, no trap, and the accessed bits the walk has already written into the directory and the table.
   * Everything else walks the page tables: a page the cache does not hold, a kind of access no walk has allowed for
   * the page yet, such as the first store to a page that was only read, and every access that traps. A walk that
   * traps also drops the page's entry, and one that finds another physical page forgets what was allowed before.
   *
   * The cache relies on one thing. A directory or table entry that a walk has read keeps its value until `dirbase`
   * is written. The i860 gives its software ITI for this: a value stored to `dirbase` with ITI set empties the
   * processor's own translation cache, for software to do once it has changed its page tables. Every store to
   * `dirbase` empties this cache, with ITI or without, and so does a reset (`SetDirbase()`). A guest that changes a
   * present entry, or clears its accessed or dirty bit, and does not write `dirbase` afterwards keeps the old
   * translation for the kinds of access already allowed, where a walk on every access would follow the change at
   * once.
   */
  struct Translation {
    std::uint32_t page = kNoTranslation;  ///< The virtual page's address, its low twelve bits clear, or `kNoTranslation` while the entry holds none.
    std::uint32_t frame = 0;              ///< The physical page's address, its low twelve bits clear; `0` while the entry holds none.
    std::uint32_t kinds = 0;              ///< The kinds of access a walk has allowed for the page, bit `n` for kind `n` of `TranslationKind()`; `0` while the entry holds none.
    HostPage host{};                      ///< The physical page's host memory and its layout where the bus offers it in place (`OfferedPage()`), which loads and stores of the page then use; no memory where it offers none and while the entry holds none.
  };

  /**
   * @brief Asks the bus for a physical page's host memory: as plain RAM (`Bus::PlainPage()`), and where it offers none,
   *        as video memory (`Bus::VideoPage()`).
   * @param address A physical address in the page.
   * @return The page's host memory with its layout, or no memory where the bus offers the page in neither.
   */
  [[nodiscard]] HostPage OfferedPage(std::uint32_t address);

  /**
   * @brief Names the kind of an access, for everything a walk of the page tables decides by.
   *
   * A walk allows or refuses an access by whether it stores data, by PSR.U, and for a store by EPSR.WP, which keeps
   * the supervisor from writing read-only pages. A load and an instruction fetch are one kind, because they differ
   * only in the trap a refused one takes, and no refused access is kept.
   *
   * Every load and store calls it, so it is inline in the core's source.
   *
   * @param store Whether the access stores data.
   * @return The kind, from `0` to `7`: bit 0 set for a store, bit 1 in user mode, bit 2 for a store under EPSR.WP.
   */
  [[nodiscard]] inline std::uint32_t TranslationKind(bool store) const;
  /** @brief Empties the translation cache, so the next access to every page walks the page tables. */
  void InvalidateTranslationCache();
  /** @brief Writes `dirbase` and empties the translation cache, whose entries hold for one value of it. @param value The register's new value. */
  void SetDirbase(std::uint32_t value);
  /** @brief Advances the execution-side DIM state at a pair boundary. Every cycle calls it, so it is inline in the core's source. */
  inline void DimSwitch();
  /** @brief Enters the trap vector and saves the architectural state. @param savepc The PC to save in FIR unless a delay slot has its own. */
  void HandleTrap(std::uint32_t savepc);
  /** @brief Restores the execution-side DIM state when `bri` returns. */
  void ReturnFromTrap();
  /** @brief Executes the one or two instructions in a delay slot. @param original_pc The branch instruction's PC. */
  void ExecuteDelaySlot(std::uint32_t original_pc);
  /** @brief Counts one effect (`Effects()`). Whatever changes more than `Fingerprint()` covers calls it. */
  void CountEffect() { ++m_Effects; }
  /**
   * @brief Notes that the instruction executing raised a fault, for the trap it leads to (`CountFaults()`).
   * @param fault The kind.
   * @param raised Whether it was raised; `false` notes nothing, for a trap bit a setter clears. `true` by default.
   */
  void RaiseFault(I860Fault fault, bool raised = true) { m_RaisedFaults |= raised ? 1U << FaultIndex(fault) : 0U; }
  /**
   * @brief Counts the faults noted since the cycle began (`RaiseFault()`) for the trap being taken, and forgets them.
   * @param by_instruction Whether an instruction raised the trap; `false` for one the external interrupt alone raised,
   *        which counts nothing.
   */
  void CountFaults(bool by_instruction);
  /**
   * @brief Notes how a cycle begins, for a fault's snapshot (`SnapshotFault()`). Every cycle calls it.
   * @param address The PC the cycle begins at.
   * @param pair The aligned pair it fetched there, the instruction at the even address in the low 32 bits.
   */
  void RecordPair(std::uint32_t address, std::uint64_t pair) {
    constexpr unsigned kHighShift = 32;
    m_PairHistory.at(m_PairsRecorded & (kI860PairHistory - 1)) = {
        .address = address, .low = static_cast<std::uint32_t>(pair), .high = static_cast<std::uint32_t>(pair >> kHighShift)};
    ++m_PairsRecorded;
  }
  /**
   * @brief Notes that the instruction executing writes floating-point registers, for a fault's snapshot
   *        (`SnapshotFault()`). Every write of `f2` to `f31` calls it; `f0` and `f1`, which always read `0`, take none.
   * @param first The first register's number, from `2` to `31`.
   * @param count How many registers from there it writes: `1`, `2` for a double, `4` for a quad load; any past `f31`
   *        are left out.
   */
  void NoteFloatWrite(std::uint32_t first, std::uint32_t count) {
    const I860FloatWrite write{.address = m_pc, .cycle = m_CyclesRun.load(std::memory_order_relaxed)};
    for (std::uint32_t index = first; index < first + count && index < kI860FloatRegisters; ++index) {
      m_FloatWrites.at(index) = write;
    }
  }
  /**
   * @brief Takes the snapshot of the trap being taken (`TakeSnapshot()`) unless one still waits to be read.
   * @param fault The kind it is taken for: `I860Fault::kInstructionAccess` or `I860Fault::kUnknownInstruction`.
   */
  void SnapshotFault(I860Fault fault);

  /** @cond */
  std::uint32_t m_iregs[32];
  std::uint8_t m_frg[32 * 4];
  std::uint32_t m_cregs[6];
  std::uint32_t m_pc;
  union {
    float s;
    double d;
  } m_KR, m_KI, m_T;
  std::uint64_t m_merge;

  struct {
    union {
      float s;
      double d;
    } val;
    struct {
      char arp;
    } stat;
  } m_A[3];

  struct {
    union {
      float s;
      double d;
    } val;
    struct {
      char mrp;
    } stat;
  } m_M[3];

  struct {
    union {
      float s;
      double d;
    } val;
    struct {
      char lrp;
    } stat;
  } m_L[3];

  struct {
    union {
      float s;
      double d;
    } val;
    struct {
      char irp;
    } stat;
  } m_G;

  int m_pin_bus_hold;
  int m_pin_reset;
  int m_exiting_readmem;
  int m_exiting_ifetch;
  int m_pc_updated;
  int m_pending_trap;
  int m_fir_gets_trap_addr;
  int m_single_stepping;
  DualMode m_Dim;
  bool m_DimOp;
  bool m_FpOpSkipped;
  std::uint32_t m_DelaySlotPc;
  bool m_DimCc;
  bool m_DimCcValid;
  std::array<std::uint64_t, 512> m_InstructionCache;         ///< Aligned instruction pairs tagged by virtual address.
  std::array<std::uint32_t, 512> m_InstructionCacheAddress;  ///< Each pair's virtual address, or `0xffffffff` when invalid.
  std::array<Translation, kTranslationEntries> m_TranslationCache{};  ///< The walked pages, each at the index its virtual page number's low ten bits give; every entry empty at the start.
  Bus *m_pBus;
  Program m_Program;
  Program *m_program;
  int m_icount;
  /// Whether execution is paused: `false` from construction and every `Reset()`. The thread that runs the core and the
  /// one that pauses it write it, and any thread reads it (`IsHalted()`).
  std::atomic<bool> m_Halted;
  bool m_ExternalInterrupt;
  /// The faults the instruction executing has raised, bit `FaultIndex()` for each kind (`RaiseFault()`): `0` from
  /// construction, at the start of each instruction (`ClearFlow()`) and once a trap has counted them.
  std::uint32_t m_RaisedFaults = 0;
  /// How many traps each kind of fault took, at the index `FaultIndex()` gives (`Faults()`): all `0` from
  /// construction. Only the thread that runs the core writes them, so each adds with a plain load and store.
  std::array<std::atomic<std::uint64_t>, kI860FaultKinds> m_FaultCounts{};
  /// The kind of the last fault: `I860Fault::kNone` until the first.
  std::atomic<I860Fault> m_LastFault{I860Fault::kNone};
  /// The address the last fault's trap saved in `fir`: `0` until the first.
  std::atomic<std::uint32_t> m_LastFaultAddress{0};
  /// How the last `kI860PairHistory` cycles began, a ring `RecordPair()` writes at `m_PairsRecorded` modulo its size:
  /// all empty from construction. Only the thread that runs the core reads and writes it.
  std::array<I860Pair, kI860PairHistory> m_PairHistory{};
  /// How many cycles `RecordPair()` has noted, from `0` at construction up. Modulo `kI860PairHistory` it is the place
  /// in `m_PairHistory` the next cycle writes, which holds the oldest cycle; it wraps at its type's limit, a multiple of
  /// the ring's size, so that place stays right.
  std::size_t m_PairsRecorded = 0;
  /// What last wrote each floating-point register, at its number (`NoteFloatWrite()`): all empty from construction.
  /// `Reset()` keeps them. Only the thread that runs the core reads and writes them.
  std::array<I860FloatWrite, kI860FloatRegisters> m_FloatWrites{};
  /// The snapshot that waits to be taken (`TakeSnapshot()`) while `m_SnapshotWaits` is `true`: empty from
  /// construction. The thread that runs the core writes it only while none waits, and `TakeSnapshot()` reads it only
  /// while one does.
  I860Snapshot m_Snapshot{};
  /// Whether `m_Snapshot` waits to be taken: `false` from construction. The core stores `true` with release once the
  /// snapshot is whole, and `TakeSnapshot()` stores `false` with release once it has copied it.
  std::atomic<bool> m_SnapshotWaits{false};
  /// The instruction pairs executed since construction, from `0` up. Only the thread that runs the core writes it, so it adds with a plain load and store; another thread reads it for the log's speed line.
  std::atomic<std::uint64_t> m_CyclesRun{0};
  /// The effects counted since construction (`Effects()`), from `0` up. Only the thread that runs the core reads and writes it.
  std::uint64_t m_Effects = 0;

  void reset_i860();
  void i860_set_pin(int pin, int val);
  void i860_gen_interrupt();
  void writememi_emu(std::uint32_t addr, int size, std::uint32_t data);
  void fp_readmem_emu(std::uint32_t addr, int size, std::uint8_t *dest);
  void fp_writemem_emu(std::uint32_t addr, int size, std::uint8_t *data, std::uint32_t wmask);
  void unrecog_opcode(std::uint32_t pc, std::uint32_t insn);
  void insn_ld_ctrl(std::uint32_t insn);
  void insn_st_ctrl(std::uint32_t insn);
  void insn_ldx(std::uint32_t insn);
  void insn_stx(std::uint32_t insn);
  void insn_fsty(std::uint32_t insn);
  void insn_fldy(std::uint32_t insn);
  void insn_pstd(std::uint32_t insn);
  void insn_ixfr(std::uint32_t insn);
  void insn_addu(std::uint32_t insn);
  void insn_addu_imm(std::uint32_t insn);
  void insn_adds(std::uint32_t insn);
  void insn_adds_imm(std::uint32_t insn);
  void insn_subu(std::uint32_t insn);
  void insn_subu_imm(std::uint32_t insn);
  void insn_subs(std::uint32_t insn);
  void insn_subs_imm(std::uint32_t insn);
  void insn_shl(std::uint32_t insn);
  void insn_shl_imm(std::uint32_t insn);
  void insn_shr(std::uint32_t insn);
  void insn_shr_imm(std::uint32_t insn);
  void insn_shra(std::uint32_t insn);
  void insn_shra_imm(std::uint32_t insn);
  void insn_shrd(std::uint32_t insn);
  void insn_and(std::uint32_t insn);
  void insn_and_imm(std::uint32_t insn);
  void insn_andh_imm(std::uint32_t insn);
  void insn_andnot(std::uint32_t insn);
  void insn_andnot_imm(std::uint32_t insn);
  void insn_andnoth_imm(std::uint32_t insn);
  void insn_or(std::uint32_t insn);
  void insn_or_imm(std::uint32_t insn);
  void insn_orh_imm(std::uint32_t insn);
  void insn_xor(std::uint32_t insn);
  void insn_xor_imm(std::uint32_t insn);
  void insn_xorh_imm(std::uint32_t insn);
  void insn_trap(std::uint32_t insn);
  void insn_intovr(std::uint32_t insn);
  void insn_bte(std::uint32_t insn);
  void insn_bte_imm(std::uint32_t insn);
  void insn_btne(std::uint32_t insn);
  void insn_btne_imm(std::uint32_t insn);
  void insn_bc(std::uint32_t insn);
  void insn_bnc(std::uint32_t insn);
  void insn_bct(std::uint32_t insn);
  void insn_bnct(std::uint32_t insn);
  void insn_call(std::uint32_t insn);
  void insn_br(std::uint32_t insn);
  void insn_bri(std::uint32_t insn);
  void insn_calli(std::uint32_t insn);
  void insn_bla(std::uint32_t insn);
  void insn_flush(std::uint32_t insn);
  void insn_fmul(std::uint32_t insn);
  void insn_fmlow(std::uint32_t insn);
  void insn_fadd_sub(std::uint32_t insn);
  void insn_dualop(std::uint32_t insn);
  void insn_frcp(std::uint32_t insn);
  void insn_frsqr(std::uint32_t insn);
  void insn_fxfr(std::uint32_t insn);
  void insn_fix(std::uint32_t insn);
  void insn_ftrunc(std::uint32_t insn);
  void insn_famov(std::uint32_t insn);
  void insn_fiadd_sub(std::uint32_t insn);
  void insn_fcmp(std::uint32_t insn);
  void insn_fzchk(std::uint32_t insn);
  void insn_form(std::uint32_t insn);
  void insn_faddp(std::uint32_t insn);
  void insn_faddz(std::uint32_t insn);
  inline void decode_exec(std::uint32_t insn, std::uint32_t non_shadow);
  void decode_escape(std::uint32_t insn);
  float get_fregval_s(int fr);
  double get_fregval_d(int fr);
  void set_fregval_s(int fr, float s);
  void set_fregval_d(int fr, double d);
  int has_delay_slot(std::uint32_t insn);
  inline std::uint64_t ifetch64(std::uint32_t pc);
  std::uint64_t fetch_pair(std::uint32_t pc);
  std::uint32_t ifetch(std::uint32_t pc);
  inline std::uint32_t get_address_translation(std::uint32_t vaddr, int is_dataref, int is_write, HostPage &host);
  std::uint32_t translate_by_walk(std::uint32_t vaddr, int is_dataref, int is_write, std::uint32_t kind);
  std::uint32_t walk_page_tables(std::uint32_t vaddr, int is_dataref, int is_write, bool &translated);
  std::uint32_t readmemi_emu(std::uint32_t addr, int size);
  float get_fval_from_optype_s(std::uint32_t insn, int optype);
  double get_fval_from_optype_d(std::uint32_t insn, int optype);

  /** @brief A pointer to one MAME instruction implementation. */
  typedef void (NdI860::*insn_func)(std::uint32_t);
  /** @brief One decode table entry. */
  struct decode_tbl_t {
    insn_func insn_exec;  ///< The instruction implementation.
    char flags;           ///< Whether decoding is complete or continues into another table.
  };
  static const decode_tbl_t decode_tbl[64];
  static const decode_tbl_t core_esc_decode_tbl[8];
  static const decode_tbl_t fp_decode_tbl[128];
  /** @endcond */
  // NOLINTEND(cppcoreguidelines-avoid-c-arrays,cppcoreguidelines-avoid-magic-numbers,cppcoreguidelines-pro-bounds-constant-array-index,cppcoreguidelines-pro-type-union-access,cppcoreguidelines-use-default-member-init,cppcoreguidelines-use-enum-class,cert-int09-c)
};

}  // namespace prvsly::dimension

#endif  // PRVSLY_EMULATOR_DIMENSION_I860_HPP_
