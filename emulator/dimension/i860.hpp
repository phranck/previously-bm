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
#include <memory>
#include <optional>
#include <utility>

namespace prvsly::dimension {

class I860Translator;

/**
 * @brief The i860 control registers, in their instruction encoding order.
 *
 * Each value is the register's number in the `csrc2` field of `ld.c` and `st.c` (`insn_ld_ctrl()`, `insn_st_ctrl()`)
 * and its index in the core's control registers, which `NdI860::ReadControl()` and `NdI860::WriteControl()` reach. The
 * decoder's `CR_` names are these values.
 */
enum class Control : std::uint8_t {
  Fir = 0,      ///< `fir`: the address a trap saves (`HandleTrap()`), which the first `ld.c` of it after the trap gives.
  Psr = 1,      ///< `psr`: the condition codes, the trap bits, user and interrupt mode, the pixel size and mask, the shift count and the dual-instruction bits a trap saves.
  Dirbase = 2,  ///< `dirbase`: the page directory's address, translation (ATE), fetching through CS8 and ITI. Every write empties the translation cache (`SetDirbase()`).
  Db = 3,       ///< `db`: the data breakpoint, which a load under PSR.BR or a store under PSR.BW to its address traps on.
  Fsr = 4,      ///< `fsr`: the rounding mode, the floating-point trap enable (FTE), the source exception (SE), the adder's overflow (AO) and the result precisions the pipelines copy into it.
  Epsr = 5,     ///< `epsr`: the processor type, stepping and data cache size, the interrupt line (INT), integer overflow (OF), big-endian data (BE) and write protection (WP).
};

/**
 * @brief The dual-instruction mode's execution state, not its saved PSR bits.
 *
 * The core keeps it, and `DimSwitch()` moves it on at each pair boundary by whether an instruction since the last
 * boundary asked for the mode: a floating-point instruction with its D bit, or the dual-mode no-op while the mode is
 * on. Everything that asks whether the mode is on asks whether the state is other than `None`. A trap saves it in
 * PSR.DIM and PSR.DS (`HandleTrap()`), and `bri` restores `Full` or `None` from PSR.DIM (`ReturnFromTrap()`).
 */
enum class DualMode : std::uint8_t {
  /// Not in the mode: a delayed branch's delay slot holds one instruction, `DelayReturnOffset()` is `8`, and a trap in
  /// a pair's high instruction saves that instruction's own address. The state from construction and after every
  /// `Reset()`. `DimSwitch()` moves to `Temp` at a boundary where an instruction asked for the mode. A trap saves
  /// PSR.DIM clear, and PSR.DS set where an instruction asked.
  None,
  /// The pair at which the mode begins or ends: `DimSwitch()` gives it after `None` where an instruction asked for
  /// the mode and after `Full` where none did, and moves on to `Full` where one asks again and to `None` where none
  /// does. The core runs it as it runs `Full`. A trap saves PSR.DIM set, and PSR.DS set where no instruction asked.
  Temp,
  /// In the mode: a delayed branch's delay slot holds two instructions (`ExecuteDelaySlot()`), `DelayReturnOffset()`
  /// is `12`, a trap in a pair's high instruction saves the pair's address, a floating-point compare keeps PSR.CC for
  /// the pair's branch (`insn_fcmp()`), and `bri` with a trap pending only clears the trap bits. `DimSwitch()` keeps
  /// it while instructions ask for the mode and moves to `Temp` at a boundary where none did. A trap saves PSR.DIM
  /// set and PSR.DS clear.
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
  /** @brief Destroys the core with its translator (`I860Translator`), which the header only declares. */
  ~NdI860();
  NdI860(const NdI860 &) = delete;
  NdI860 &operator=(const NdI860 &) = delete;
  NdI860(NdI860 &&) = delete;
  NdI860 &operator=(NdI860 &&) = delete;

  /** @brief Restores the reset state, including CS8 execution. */
  void Reset();

  /** @brief Executes one aligned 64-bit instruction pair, including trap and interrupt handling: `RunCycles(1)`. */
  void RunCycle();

  /**
   * @brief Executes `count` aligned 64-bit instruction pairs in a row, as many calls of `RunCycle()` would.
   *
   * The pause is looked at once, before the first pair: a paused core executes none. Only the thread that runs the
   * core pauses it between batches (`Pause()`), so this answers as a test before each pair would. Every pair counts
   * (`CyclesRun()`) as it executes.
   *
   * A pair the instruction cache holds executes from its decoded form (`m_DecodedPairs`) where it is plain or dual
   * (`KindOfPair()`) and PSR.KNF is clear, unless the external interrupt is asserted while PSR.IM is set or
   * `UseDecodedPairs()` turned that off. Such a pair runs in a translated block where one begins at the PC
   * (`I860Translator::Run()`). The same thread changes the interrupt between batches only
   * (`SetExternalInterrupt()`), so it holds for the whole batch.
   *
   * @param count How many pairs: `0` or less executes none.
   */
  void RunCycles(int count);

  /**
   * @brief Executes batches of `batch_cycles` pairs, as `RunCycles(batch_cycles)` does for each, and goes on to the
   *        next batch only where the last one had an effect (`Effects()`) and fewer than `batches` have run.
   *
   * A batch with an effect is one after which `I860Rest::OnlyWaits()` only notes the new count, so its caller runs the
   * next batch anyway. A translated block crosses such a batch end in its own code. A paused core executes none and
   * counts one batch.
   *
   * @param batches The most batches, `1` or more.
   * @param batch_cycles The pairs of each batch, `1` or more.
   * @return The batches run, from `1` to `batches`. `LastBatchEffects()` then gives the effects at the last one's start.
   */
  int RunBatches(int batches, int batch_cycles);

  /** @brief The effects (`Effects()`) at the start of the last batch `RunBatches()` ran. @return The count; `0` before the first call. */
  [[nodiscard]] std::uint64_t LastBatchEffects() const { return m_BatchStartEffects; }

  /** @brief Changes the external interrupt level. @param active Whether INT is asserted. */
  void SetExternalInterrupt(bool active);

  /** @brief Stops or resumes instruction execution. @param paused Whether execution is paused. */
  void Pause(bool paused) { m_Halted.store(paused, std::memory_order_relaxed); }

  /**
   * @brief Lets `RunCycles()` execute plain and dual pairs from their decoded form (`StepPair<true>()`), or every pair
   *        the general way, for a test that compares the two. The core behaves the same either way, only slower without.
   * @param enabled Whether plain and dual pairs take the decoded form, as they do from construction on.
   */
  void UseDecodedPairs(bool enabled) { m_UseDecodedPairs = enabled; }

  /**
   * @brief Lets `RunCycles()` run plain and dual pairs as translated AArch64 code (`I860Translator`), or from their decoded form
   *        alone, for a test that compares the two. The core behaves the same either way.
   * @param enabled Whether to translate. It takes effect only where the translator has code memory
   *        (`I860Translator::Available()`), which is where it is on from construction; elsewhere it stays off.
   */
  void UseTranslation(bool enabled);

  /** @brief How many blocks the translator has made since construction. @return The count, from `0` up; a test reads it. */
  [[nodiscard]] std::uint64_t TranslatedBlocks() const;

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
   * which a cycle writes before it reads it. And it leaves out what is nothing of the i860's: the counts of cycles,
   * effects and faults, the record of the last cycles and of what last wrote each floating-point register, a fault's
   * snapshot (`TakeSnapshot()`), and whether the core is paused, which whoever runs the core asks by `IsHalted()`.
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
  /// The translator reads the instruction cache, the decoded pairs and the fields a cycle changes, at their addresses.
  friend class I860Translator;

  /**
   * @brief MAME's names for the control registers' indices in `m_cregs`, which its decoder and the `GET_` and `SET_`
   *        macros of `i860dec.hxx` use. Each is the value of its `Control`, so the two numberings are one.
   */
  enum {
    CR_FIR = static_cast<int>(Control::Fir),          ///< `fir`'s index, `Control::Fir`.
    CR_PSR = static_cast<int>(Control::Psr),          ///< `psr`'s index, `Control::Psr`.
    CR_DIRBASE = static_cast<int>(Control::Dirbase),  ///< `dirbase`'s index, `Control::Dirbase`.
    CR_DB = static_cast<int>(Control::Db),            ///< `db`'s index, `Control::Db`.
    CR_FSR = static_cast<int>(Control::Fsr),          ///< `fsr`'s index, `Control::Fsr`.
    CR_EPSR = static_cast<int>(Control::Epsr),        ///< `epsr`'s index, `Control::Epsr`.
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
    /**
     * @brief Gives these calls as MAME's decoder reaches its address space, through a pointer
     *        (`m_program->read_dword()`).
     * @return This object.
     */
    Program *operator->() { return this; }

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
  /// How many instruction pairs the instruction cache holds: `512`, direct mapped by bits 3 to 11 of a pair's virtual address, so 4 KiB of adjoining instructions never share an entry.
  static constexpr std::size_t kInstructionCacheEntries = 512;
  /// An instruction cache entry's address while it holds no pair: `0xffffffff`, which is no pair's address, as a pair's low three bits are clear.
  static constexpr std::uint32_t kNoInstructionPair = 0xffffffffU;
  /// The bits of an instruction that hold its primary opcode: the top six, `0xfc000000`.
  static constexpr std::uint32_t kPrimaryOpcodeMask = 0xfc000000U;
  /// The primary opcode bits of every floating-point and graphics instruction, the floating-point escape format: `0x48000000`. `SkipFloatingInstruction()` skips such an instruction while PSR.KNF is set.
  static constexpr std::uint32_t kFloatingFormat = 0x48000000U;
  /// The dual-instruction mode's no-op, `d.fnop`: `0xb0000200`, which keeps the mode on where it is on (`MarkDualInstruction()`).
  static constexpr std::uint32_t kDualNop = 0xb0000200U;
  /// The D bit of a floating-point instruction, which asks for the dual-instruction mode: bit 9, `0x200` (`HasDualBit()`).
  static constexpr std::uint32_t kDualBit = 0x200U;
  /// The address the i860 starts at after a reset and enters at every trap: `0xffffff00`, the last 256 bytes of its address space. `reset_i860()` and `HandleTrap()` set `m_pc` to it.
  static constexpr std::uint32_t kTrapVector = 0xffffff00U;
  /// PSR.KNF, which makes the core skip the next floating-point instruction: bit 15, `0x8000`. Only `st.c` sets it,
  /// and the cycle that skipped an instruction clears it (`SkipFloatingInstruction()`, `EndCycle()`).
  static constexpr std::uint32_t kPsrKnf = 1U << 15;
  /**
   * @brief Says whether the true sum of two signed 32-bit integers is negative, as `adds` sets PSR.CC and `bla` clears
   *        PSR.LCC by it (Intel's i860 Programmer's Reference Manual, sections 7.7 and 7.11). The sum is taken in 64
   *        bits, where it always fits, so the most negative operand needs no negation.
   * @param first One operand's bits.
   * @param second The other operand's bits.
   * @return `true` where the sum is below `0`.
   */
  [[nodiscard]] static constexpr bool SignedSumNegative(std::uint32_t first, std::uint32_t second) {
    return static_cast<std::int64_t>(static_cast<std::int32_t>(first)) + static_cast<std::int64_t>(static_cast<std::int32_t>(second)) < 0;
  }
  /// The bits of a shift count the i860 uses: the low five, `0x1f`, as section 7.8 of Intel's i860 Programmer's Reference Manual takes shift counts modulo 32. `insn_shl()`, `insn_shr()`, `insn_shra()` and their constant forms mask their count with it, so no count of 32 or more and no negative constant reaches the C++ shift.
  static constexpr std::uint32_t kShiftCountMask = 0x1fU;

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
   *
   * With translation off the cache holds physical pages instead (`get_physical_page()`): each entry a page as itself,
   * with no kind of access allowed, so that it answers only the page's host memory. Turning translation on or off
   * writes `dirbase`, which empties the cache, so the two kinds of entry never meet.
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
  /** @brief Empties the translation cache, so the next access to every page walks the page tables, or with translation off asks the bus for the page again. */
  void InvalidateTranslationCache();
  /** @brief Writes `dirbase` and empties the translation cache, whose entries hold for one value of it. @param value The register's new value. */
  void SetDirbase(std::uint32_t value);
  /** @brief Advances the execution-side DIM state at a pair boundary. Every cycle calls it, so it is inline in the core's source. */
  inline void DimSwitch();
  /**
   * @brief Executes one aligned 64-bit instruction pair of a running core and counts it, with its traps and the
   *        external interrupt. `RunCycles()` calls it for each pair, so it is inline in the core's source.
   *
   * Both forms execute the pair alike. The decoded form takes the pair and its handlers from the instruction cache and
   * `m_DecodedPairs` and leaves out what cannot change anything for it (`KindOfPair()`): `MarkDualInstruction()` for a
   * plain pair, `SkipFloatingInstruction()`, the look up in the decode table, and the external interrupt, which its
   * caller takes (`TakeExternalInterrupt()`).
   *
   * @tparam kPlainPair `true` where the caller has found the pair at `index` in the instruction cache, its entry in
   *         `m_DecodedPairs` plain or dual, PSR.KNF clear, and the external interrupt low or PSR.IM clear
   *         (`RunToBatchEnd()`); `false` for every other pair, which is fetched here.
   * @param index The pair's entry in the instruction cache (`InstructionCacheIndex()`); the general form ignores it.
   */
  template <bool kPlainPair>
  inline void StepPair(std::size_t index);
  /**
   * @brief Ends a cycle as every form of `StepPair()` ends it: clears PSR.KNF where it made the core skip a
   *        floating-point instruction, and moves the dual-instruction state on (`DimSwitch()`) where the next cycle
   *        begins at a pair's low instruction. Every cycle calls it, so it is inline in the core's source.
   */
  inline void EndCycle();
  /**
   * @brief Ends a translated cycle (`I860Translator`) whose handler set a trap or the PC, or that ends its block, as
   *        `StepPair<true>()` ends it: takes the pending trap, if any, and then `EndCycle()`.
   * @param core The core.
   * @param savepc The address of the instruction whose handler ran last, which a trap saves in `fir`, except for a
   *        pair's high instruction in the dual-instruction mode: there the trap saves `start` and clears `m_FpOpSkipped`.
   * @param start The address the cycle began at.
   */
  static void TranslatedCycleEnds(NdI860 &core, std::uint32_t savepc, std::uint32_t start);
  /**
   * @brief Executes pairs until `m_PairsRecorded` reaches `m_BatchEnd`, each plain or dual one from its translated
   *        block or its decoded form and every other the general way, as `RunCycles()` describes. A block may move
   *        `m_BatchEnd` on at a batch end (`RunBatches()`). The caller has looked at the pause.
   */
  void RunToBatchEnd();
  /**
   * @brief Names the instruction cache entry of an aligned pair, by bits 3 to 11 of its virtual address. Every cycle
   *        and the translator call it.
   * @param vaddr The pair's virtual address, its low three bits clear.
   * @return The entry, from `0` to `kInstructionCacheEntries - 1`.
   */
  [[nodiscard]] static std::size_t InstructionCacheIndex(std::uint32_t vaddr) {
    constexpr unsigned kPairShift = 3;
    return (vaddr >> kPairShift) & (kInstructionCacheEntries - 1);
  }
  /** @brief Which form of `StepPair()` a pair the instruction cache holds may take, by its instructions (`KindOfPair()`). */
  enum class PairKind : std::uint8_t {
    kGeneral,  ///< Only the general form, fetched and decoded: an `st.c` may set PSR.KNF for its high instruction. The kind of an entry that holds no pair.
    kPlain,    ///< The decoded form, which leaves out `MarkDualInstruction()`, or a translated block.
    kDual,     ///< The decoded form, which calls `MarkDualInstruction()` for its low instruction, or a translated block that does the same: an instruction asks for the dual-instruction mode.
  };
  /**
   * @brief What a pair leaves `MarkDualInstruction()` and `SkipFloatingInstruction()` to change wherever it begins with
   *        PSR.KNF clear, which decides the form of `StepPair()` it may take (`RunToBatchEnd()`).
   *
   * `SkipFloatingInstruction()` skips a floating-point instruction only while PSR.KNF is set, and only `st.c` sets
   * PSR.KNF. So a pair whose low instruction is `st.c` and whose high one is a floating-point instruction
   * (`kFloatingFormat`) is general, as the `st.c` may set PSR.KNF for it. Of the others, a pair is dual where either
   * instruction asks for the dual-instruction mode, a floating-point instruction with its D bit or `d.fnop`
   * (`kDualNop`), and plain where neither does.
   *
   * @param low The instruction at the pair's lower address.
   * @param high The instruction four above it.
   * @return `PairKind::kPlain`, `PairKind::kDual` or `PairKind::kGeneral`, as above.
   */
  [[nodiscard]] static PairKind KindOfPair(std::uint32_t low, std::uint32_t high);
  /**
   * @brief Whether an instruction is a floating-point instruction (`kFloatingFormat`) with its D bit (`kDualBit`) set,
   *        which asks for the dual-instruction mode. `MarkDualInstruction()` and `KindOfPair()` ask it.
   * @param insn The instruction.
   * @return `true` for such an instruction, `false` for every other one, `d.fnop` (`kDualNop`) included.
   */
  [[nodiscard]] static bool HasDualBit(std::uint32_t insn) {
    return (insn & (kPrimaryOpcodeMask | kDualBit)) == (kFloatingFormat | kDualBit);
  }
  /**
   * @brief Takes the external interrupt after a cycle where it is asserted and PSR.IM is set, as every form of
   *        `StepPair()` does at a cycle's end. Every cycle with the interrupt asserted calls it, so it is inline in the
   *        core's source.
   */
  inline void TakeExternalInterrupt();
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

  /**
   * @brief Which data access of the instruction executing the page tables refused, as `m_exiting_readmem` holds it.
   *
   * Each routine that translates a data address stores its own value where the walk refuses the access
   * (`get_address_translation()`). The instructions ask only whether the value is still `kNoAccessFault`, and leave their
   * registers as they are where it is not.
   */
  enum AccessFault : int {
    kNoAccessFault = 0,      ///< No data access has been refused: the value from construction, from every `Reset()` and after every `ClearFlow()`.
    kIntegerLoadFault = 1,   ///< An integer load was refused (`readmemi_emu()`).
    kIntegerStoreFault = 2,  ///< An integer store was refused (`writememi_emu()`).
    kFloatLoadFault = 3,     ///< A floating-point load was refused (`fp_readmem_emu()`).
    kFloatStoreFault = 4,    ///< A floating-point store was refused (`fp_writemem_emu()`).
  };

  /** @brief A floating-point value as a pipeline stage or one of the special registers `KR`, `KI` and `T` holds it. */
  union FloatValue {
    float s;   ///< The value in single precision, which an instruction with single-precision operands or results reads and writes.
    double d;  ///< The value in double precision, which an instruction with double-precision operands or results reads and writes.
  };

  /** @brief One stage of the adder pipeline (`m_A`). */
  struct AdderStage {
    FloatValue val;  ///< The stage's result, in `val.s` or `val.d` as `stat.arp` says.
    struct {
      char arp;  ///< The adder's result precision: `1` where `val` holds a double-precision result, `0` where it holds a single-precision one.
    } stat;      ///< The stage's result status.
  };

  /** @brief One stage of the multiplier pipeline (`m_M`). */
  struct MultiplierStage {
    FloatValue val;  ///< The stage's product, in `val.s` or `val.d` as `stat.mrp` says.
    struct {
      char mrp;  ///< The multiplier's result precision: `1` where `val` holds a double-precision product, `0` where it holds a single-precision one.
    } stat;      ///< The stage's result status.
  };

  /** @brief One stage of the load pipeline (`m_L`). */
  struct LoadStage {
    FloatValue val;  ///< What the stage holds of a pipelined load, in `val.s` or `val.d` as `stat.lrp` says.
    struct {
      char lrp;  ///< The load's result precision: `1` where `val` holds the eight bytes of a double-precision load, `0` where it holds the four of a single-precision one.
    } stat;      ///< The stage's result status.
  };

  /** @brief The one stage of the graphics pipeline (`m_G`). */
  struct GraphicsStage {
    FloatValue val;  ///< The stage's result, in `val.s` or `val.d` as `stat.irp` says.
    struct {
      char irp;  ///< The graphics unit's result precision: `1` where `val` holds a 64-bit result, `0` where it holds a 32-bit one.
    } stat;      ///< The stage's result status.
  };

  /**
   * @brief The integer registers `r0` to `r31`, at their numbers.
   *
   * Every instruction reads and writes them through `get_iregval` and `set_iregval` (`i860dec.hxx`), which keep `r0` at
   * `0` by dropping every write to it. Each other register holds any 32-bit value. All are `0` from construction, and
   * `Reset()` (`reset_i860()`) sets `r0` to `0` and every other register to the pattern MAME writes for a value the i860
   * leaves undefined at reset. `ReadInteger()`, `WriteInteger()`, `Fingerprint()` and a fault's snapshot
   * (`SnapshotFault()`) reach them from outside the decoder. Translated code reaches the fields up to `m_BatchCycles`
   * at offsets from here, so the array is aligned as a double word is.
   */
  alignas(sizeof(std::uint64_t)) std::uint32_t m_iregs[32];
  /**
   * @brief The floating-point register file, `f0` to `f31`, four bytes each, in reverse order.
   *
   * Register `n` lies at the byte offset `(31 - n) * 4`, its most significant byte first. A double-precision pair `n` and
   * `n + 1`, with `n` even, is the eight bytes from `(31 - (n + 1)) * 4`, so its high word is in `n + 1`, and a quad load
   * into `n` fills `n` to `n + 3` from `(31 - (n + 3)) * 4`. `f0` and `f1` always read `0`: `set_fregval_s()` and
   * `set_fregval_d()` write zeros there, and a scalar load leaves them alone (`insn_fldy()`). Floating-point loads and
   * stores move bytes between memory and this array directly (`insn_fldy()`, `insn_fsty()`, `insn_pstd()`), and every
   * other access goes through `get_fregval_s()`, `get_fregval_d()`, `set_fregval_s()`, `set_fregval_d()`,
   * `ReadFloat32Bits()` and `ReadFloat64Bits()`. Every byte is `0` from construction, and `Reset()` writes `0.0` to every
   * register.
   */
  std::uint8_t m_frg[32 * 4];
  /**
   * @brief The control registers, at the index their `Control` names: `fir`, `psr`, `dirbase`, `db`, `fsr` and `epsr`.
   *
   * `ld.c` and `st.c` read and write them (`insn_ld_ctrl()`, `insn_st_ctrl()`), and the decoder reads and changes their
   * bits through the `GET_` and `SET_` macros of `i860dec.hxx`. `st.c` leaves `fir` alone, keeps the bits of `psr` and
   * `epsr` that user mode may not change, keeps the processor type, stepping and cache size in `epsr` and the bits of
   * `fsr` it does not write, and empties the translation cache on every write of `dirbase` (`SetDirbase()`).
   * `SetExternalInterrupt()` sets and clears the INT bit of `epsr`. All are `0` from construction. `Reset()`
   * (`reset_i860()`) clears `psr` and `fsr`, sets `epsr` to an i860XR's processor type, stepping and data cache size with
   * every other bit clear, sets `dirbase` to its CS8 bit alone, so the i860 starts with translation off and fetches
   * through `Bus::ReadCs8()`, and sets `fir` to the pattern MAME writes for a value the i860 leaves undefined. It leaves
   * `db` as it was.
   */
  std::uint32_t m_cregs[6];
  /**
   * @brief The program counter: the virtual address of the instruction executing.
   *
   * `RunCycle()` executes the aligned pair it lies in, from the pair's low instruction where bit 2 is clear and from the
   * high one where it is set, and moves it on to the next instruction unless a branch set it (`m_pc_updated`). `0` from
   * construction, and `kTrapVector` after every `Reset()` and every trap (`HandleTrap()`). `Pc()` and `Fingerprint()`
   * read it.
   */
  std::uint32_t m_pc;
  /**
   * @brief The dual-operation register `KR`, a constant that `pfam`, `pfsm`, `pfmam` and `pfmsm` can multiply by.
   *
   * `insn_dualop()` reads it as an operand and loads it from `fsrc1` where the entry of `src_opers` (`i860dec.hxx`) for
   * the instruction's data path control says so, in `s` or in `d` as the instruction's source precision says. `0` from
   * construction and after every `Reset()`.
   */
  FloatValue m_KR;
  /** @brief The dual-operation register `KI`, the second such constant, which `insn_dualop()` reads and loads as it does `m_KR`. `0` from construction and after every `Reset()`. */
  FloatValue m_KI;
  /**
   * @brief The dual-operation register `T`, which holds a product of the multiplier for the adder.
   *
   * `insn_dualop()` loads it from the multiplier pipeline's last stage, with that stage's precision, where the entry of
   * `src_opers` for the instruction's data path control says so, and reads it as an operand of the adder. `0` from
   * construction and after every `Reset()`.
   */
  FloatValue m_T;
  /**
   * @brief The 64-bit `MERGE` register, in which the graphics instructions put pixels together.
   *
   * `faddp` and `faddz` shift it right and gather in it the bits of their sums that the pixel size in PSR.PS selects
   * (`insn_faddp()`, `insn_faddz()`). `form` ORs it into its result and clears it (`insn_form()`), and `fzchkl` and
   * `fzchks` clear it (`insn_fzchk()`). Any 64-bit value; `0` from construction and after every `Reset()`.
   */
  std::uint64_t m_merge;
  /**
   * @brief The adder pipeline's three stages, the first at index `0` and the last at `2`.
   *
   * A pipelined adder instruction writes its destination from the last stage, moves every stage on by one and puts its
   * own result into the first: `pfadd`, `pfsub` and `pfamov` (`insn_fadd_sub()`, `insn_famov()`), the comparisons
   * `pfgt`, `pfle` and `pfeq`, which put `0` into the first stage (`insn_fcmp()`), and the adder of the dual operations
   * (`insn_dualop()`). Each copies the middle stage's precision into `fsr`. The dual operations also read the last
   * stage as an operand (`get_fval_from_optype_s()`, `get_fval_from_optype_d()`). Every stage holds `0` in single
   * precision from construction, and `Reset()` keeps them.
   */
  AdderStage m_A[3];
  /**
   * @brief The multiplier pipeline's stages, the first at index `0`.
   *
   * All three are used for a single-precision source and for `pfmul3.dd`, and the first two for any other
   * double-precision source, whose last stage is then the second. A pipelined multiply writes its destination from the
   * last stage, moves the stages on and puts its product into the first (`insn_fmul()`), as the multiplier of the dual
   * operations does, which also reads the last stage as an operand and loads `m_T` from it (`insn_dualop()`). Each
   * copies the precision of the stage before the last into `fsr`. Every stage holds `0` in single precision from
   * construction, and `Reset()` keeps them.
   */
  MultiplierStage m_M[3];
  /**
   * @brief The load pipeline's three stages, the first at index `0` and the last at `2`.
   *
   * `pfld.l` and `pfld.d` write their destination from the last stage, move the stages on and put what they loaded into
   * the first, in double precision for eight bytes and in single precision for four (`insn_fldy()`). Each copies the
   * middle stage's precision into `fsr`. A load the page tables refuse changes no stage. Every stage holds `0` in single
   * precision from construction, and `Reset()` keeps them.
   */
  LoadStage m_L[3];
  /**
   * @brief The graphics pipeline's one stage.
   *
   * The pipelined forms of `fiadd`, `fisub`, `fzchkl`, `fzchks`, `form`, `faddp` and `faddz` write their destination
   * from it and put their own result into it (`insn_fiadd_sub()`, `insn_fzchk()`, `insn_form()`, `insn_faddp()`,
   * `insn_faddz()`). It holds `0` in single precision from construction, and `Reset()` keeps it.
   */
  GraphicsStage m_G;

  /**
   * @brief Which data access of the instruction executing the page tables refused, one of `AccessFault`.
   *
   * `kNoAccessFault` from construction, every `Reset()` and every `ClearFlow()`. `insn_ldx()`, `insn_stx()` and
   * `insn_fldy()` read it to leave their registers and the load pipeline as they are after a refused access.
   */
  int m_exiting_readmem;
  /// Whether the page tables refused the fetch of the pair executing (`fetch_pair()`): `1` then, and `decode_exec()` executes nothing; `0` from construction, every `Reset()`, every `ClearFlow()` and every fetch that translates.
  int m_exiting_ifetch;
  /// Whether the instruction executing set `m_pc` itself, as every branch does: `1` then, and `RunCycle()` leaves `m_pc` where the branch put it; `0` from construction, every `Reset()` and every `ClearFlow()`.
  int m_pc_updated;
  /**
   * @brief The trap that waits to be taken at the end of the instruction executing, as a set of the `TRAP_` flags of
   *        `i860dec.hxx`.
   *
   * `0` where none waits: from construction, every `Reset()` and every `ClearFlow()`. `TRAP_NORMAL` is set where an
   * instruction raised it, `TRAP_IN_DELAY_SLOT` beside it where the instruction in a delay slot did, so that
   * `HandleTrap()` saves `m_DelaySlotPc` in `fir`, and `TRAP_WAS_EXTERNAL` where the external interrupt raised it
   * (`RunCycle()`). `HandleTrap()` counts the faults only for a trap with `TRAP_NORMAL` (`CountFaults()`).
   */
  int m_pending_trap;
  /// Whether the next `ld.c` of `fir` gives the address the last trap saved there (`1`), as `HandleTrap()` sets it, rather than the `ld.c`'s own address (`0`); `insn_ld_ctrl()` and `ReturnFromTrap()` clear it. `0` from construction and every `Reset()`. `Fingerprint()` covers it.
  int m_fir_gets_trap_addr;
  /**
   * @brief The dual-instruction mode's execution state.
   *
   * `DualMode::None` from construction and every `Reset()`. `DimSwitch()` moves it on at each pair boundary by
   * `m_DimOp`, `HandleTrap()` saves it in PSR.DIM and PSR.DS, and `ReturnFromTrap()` restores it. In a mode other than
   * `DualMode::None`, a trap in a pair's high instruction saves the pair's address, and a delayed branch's delay slot
   * holds two instructions (`ExecuteDelaySlot()`, `DelayReturnOffset()`). `Fingerprint()` covers it.
   */
  DualMode m_Dim;
  /// Whether an instruction since the last pair boundary asked for the dual-instruction mode (`MarkDualInstruction()`): a floating-point instruction with its D bit, or the dual-mode no-op while the mode is on. `DimSwitch()` reads and clears it, and `ReturnFromTrap()` restores it from PSR.DS. `false` from construction and every `Reset()`. `Fingerprint()` covers it.
  bool m_DimOp;
  /// Whether PSR.KNF made the core skip a floating-point instruction in this cycle (`SkipFloatingInstruction()`): `RunCycle()` then clears KNF and this flag at the cycle's end, and a delay slot that finds it set clears both and does not execute its first instruction (`ExecuteDelaySlot()`). `false` from construction and every `Reset()`.
  bool m_FpOpSkipped;
  /// The address of the instruction in the delay slot being executed (`ExecuteDelaySlot()`), which `HandleTrap()` saves in `fir` for a trap taken there (`TRAP_IN_DELAY_SLOT`): `0` from construction and every `Reset()`.
  std::uint32_t m_DelaySlotPc;
  /// The condition code from before a floating-point compare in a dual-instruction pair (`insn_fcmp()`), on which the pair's `bc` or `bnc` branches while `m_DimCcValid` is set: `false` from construction, every `Reset()` and every trap (`HandleTrap()`).
  bool m_DimCc;
  /// Whether `m_DimCc` holds for the pair executing: a compare in the dual-instruction mode sets it, and the start of every cycle, a delay slot (`ExecuteDelaySlot()`) and every trap clear it. While it is set, an integer instruction leaves PSR.CC as it is (`SetConditionCode()`). `false` from construction and every `Reset()`.
  bool m_DimCcValid;
  /// The effects counted since construction (`Effects()`), from `0` up. Only the thread that runs the core reads and writes it.
  std::uint64_t m_Effects = 0;
  /// `m_Effects` at the start of the batch running, which a batch end compares with it (`RunBatches()`): `0` from construction.
  std::uint64_t m_BatchStartEffects = 0;
  /// The `m_PairsRecorded` at which the batch running has no cycle left: `0` from construction, and set by `RunCycles()` and `RunBatches()`.
  std::size_t m_BatchEnd = 0;
  /// The `m_PairsRecorded` at which the call running has no batch left: equal to `m_BatchEnd` in `RunCycles()`, `0` from construction.
  std::size_t m_RoundEnd = 0;
  /// The pairs of each batch of `RunBatches()`, by which a batch end moves `m_BatchEnd` on: `0` from construction, as no batch has run.
  std::size_t m_BatchCycles = 0;
  /// The instruction cache: each entry an aligned pair, the instruction at the lower address in the low 32 bits, at the index bits 3 to 11 of its virtual address give (`ifetch64()`, `fetch_pair()`). An entry holds a pair only while `m_InstructionCacheAddress` names it. Every entry is `0` from construction and after every `InvalidateInstructionCache()`.
  std::array<std::uint64_t, kInstructionCacheEntries> m_InstructionCache;
  /// Each instruction cache entry's virtual address, or `kNoInstructionPair` while it holds none. Every entry holds none from construction on, as the constructor's `Reset()` empties the cache, and again after every `InvalidateInstructionCache()`, which a reset and a write of `dirbase` with ITI set call.
  std::array<std::uint32_t, kInstructionCacheEntries> m_InstructionCacheAddress;
  std::array<Translation, kTranslationEntries> m_TranslationCache{};  ///< The walked pages with translation on, and the physical pages with it off (`Translation`), each at the index its page number's low ten bits give; every entry empty at the start.
  /// The board's memory, which the constructor's `bus` names and which outlives the core; never `nullptr`.
  Bus *m_pBus;
  /// MAME's address space calls, which forward to `m_pBus` with EPSR.BE as the byte order, and through which the decoder reaches every address the bus offers no page for in place. It has MAME's name for its address space, which the decoder calls through `->`.
  Program m_program;
  /// The translator of hot plain and dual pairs into AArch64 code, made by the constructor; never `nullptr` after it. `fetch_pair()` tells it each refill; an emptied cache needs no word, as its blocks look at the cache's addresses themselves.
  std::unique_ptr<I860Translator> m_Translator;
  /// Whether execution is paused: `false` from construction and every `Reset()`. The thread that runs the core and the
  /// one that pauses it write it, and any thread reads it (`IsHalted()`).
  std::atomic<bool> m_Halted;
  /// The level of the external interrupt line as `SetExternalInterrupt()` sets it: `true` while INT is asserted, and `RunCycle()` then sets PSR.IN and takes the interrupt's trap at the end of a cycle while PSR.IM is set. `false` from construction and every `Reset()`. `Fingerprint()` covers it.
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

  /** @brief Sets the power-on state as MAME's decoder defines it, with which `Reset()` ends: `m_pc` at `kTrapVector`, the registers, the control registers and `KR`, `KI`, `T` and `MERGE` as their own comments say, translation off with CS8 on (`SetDirbase()`), and both caches empty. */
  void reset_i860();
  /**
   * @brief Stores an integer of 1, 2 or 4 bytes, as `st.b`, `st.s` and `st.l` do, which counts as an effect (`Effects()`).
   *
   * With translation on (DIRBASE.ATE) the address goes through `get_address_translation()`, and a store the page tables
   * refuse sets `m_exiting_readmem` to `kIntegerStoreFault` and writes nothing. With translation off the page comes from
   * `get_physical_page()`. A store whose address, rounded down to its
   * width, matches `db` while PSR.BW is set takes a data access trap instead. An aligned store to a page the bus offers in
   * place is written there, followed by `Bus::VideoStored()` for video memory, and every other store goes through
   * `m_program`.
   *
   * @param addr The virtual address, or the physical one with translation off.
   * @param size The width in bytes: `1`, `2` or `4`; any other fails an assertion.
   * @param data The value, whose low `size` bytes are stored in the byte order EPSR.BE chooses.
   */
  void writememi_emu(std::uint32_t addr, int size, std::uint32_t data);
  /**
   * @brief Loads 4, 8 or 16 bytes for the floating-point registers or the load pipeline, as `fld` and `pfld` do.
   *
   * Translation, a load the page tables refuse (`kFloatLoadFault`) and the match with `db` under PSR.BR are as
   * `readmemi_emu()` has them, and `dest` is left as it is after either trap.
   *
   * @param addr The virtual address, or the physical one with translation off.
   * @param size The width in bytes: `4`, `8` or `16`; any other fails an assertion.
   * @param dest Where the `size` bytes go, in the order the register file keeps them (`m_frg`).
   */
  void fp_readmem_emu(std::uint32_t addr, int size, std::uint8_t *dest);
  /**
   * @brief Stores 4, 8 or 16 bytes of the register file, as `fst` and `pst.d` do, which counts as an effect (`Effects()`).
   *
   * Translation, the match with `db` under PSR.BW and the way to the bus are as `writememi_emu()` has them, and a store
   * the page tables refuse sets `m_exiting_readmem` to `kFloatStoreFault` and writes nothing.
   *
   * @param addr The virtual address, or the physical one with translation off.
   * @param size The width in bytes: `4`, `8` or `16`; any other fails an assertion.
   * @param data The `size` bytes to store, in the order the register file keeps them (`m_frg`).
   * @param wmask For eight bytes, which of them the store writes: bit 7 for the byte at `addr + 7`, taken from `data[0]`,
   *        down to bit 0 for the byte at `addr`, taken from `data[7]`. `pst.d` passes the bytes its pixel mask selects,
   *        and every other store all eight. It is ignored for four and sixteen bytes.
   */
  void fp_writemem_emu(std::uint32_t addr, int size, std::uint8_t *data, std::uint32_t wmask);
  /**
   * @brief Takes the instruction trap for an instruction the decoder does not know: sets PSR.IT, notes
   *        `I860Fault::kUnknownInstruction` (`RaiseFault()`) and makes the trap pending (`TRAP_NORMAL`).
   * @param pc The instruction's address, which it does not read; MAME's decoder passes it.
   * @param insn The instruction word, which it does not read; MAME's decoder passes it.
   */
  void unrecog_opcode(std::uint32_t pc, std::uint32_t insn);
  /** @brief Executes an instruction whose primary opcode the i860 lacks: the instruction trap (`unrecog_opcode()`), for the empty entries of `decode_tbl`. @param insn The instruction word. */
  void insn_unknown(std::uint32_t insn);
  /** @brief Executes `ld.c csrc2,idest`, which copies a control register into an integer register. The first `ld.c` of `fir` after a trap gives the address the trap saved, and every other gives the `ld.c`'s own address and stores it in `fir` (`m_fir_gets_trap_addr`). A register number above that of `epsr` warns on standard error and does nothing. @param insn The instruction word. */
  void insn_ld_ctrl(std::uint32_t insn);
  /** @brief Executes `st.c isrc1,csrc2`, which writes an integer register into a control register and counts as an effect (`Effects()`). It leaves `fir` alone and keeps the bits of `psr`, `epsr` and `fsr` that `m_cregs` names. A write of `dirbase` empties the translation cache (`SetDirbase()`), and one with ITI set also empties the instruction cache and clears ITI in `isrc1` itself. A register number above that of `epsr` warns on standard error and does nothing. @param insn The instruction word. */
  void insn_st_ctrl(std::uint32_t insn);
  /** @brief Executes `ld.b`, `ld.s` and `ld.l`, whose address is `isrc2` plus `isrc1` or plus a 16-bit displacement: loads 1, 2 or 4 bytes (`readmemi_emu()`), sign-extends a byte or a 16-bit word, and writes `idest` unless the load trapped. An address not aligned to the width takes a data access trap. @param insn The instruction word. */
  void insn_ldx(std::uint32_t insn);
  /** @brief Executes `st.b`, `st.s` and `st.l`, whose address is `isrc2` plus the split 16-bit displacement with its low bits cleared to the width: stores the low 1, 2 or 4 bytes of `isrc1` there (`writememi_emu()`), without checking the address's alignment. @param insn The instruction word. */
  void insn_stx(std::uint32_t insn);
  /** @brief Executes `fst.l`, `fst.d` and `fst.q`, whose address is `isrc2` plus `isrc1` or plus a 16-bit displacement, written back to `isrc2` where the instruction asks for the increment: stores 4, 8 or 16 bytes from `fdest` on (`fp_writemem_emu()`). An unaligned address takes a data access trap, and an increment with `isrc1` the same register as `isrc2` warns on standard error and stores nothing. @param insn The instruction word. */
  void insn_fsty(std::uint32_t insn);
  /** @brief Executes `fld.l`, `fld.d`, `fld.q`, `pfld.l` and `pfld.d`, addressed as `insn_fsty()` says, which counts as an effect (`Effects()`): loads 4, 8 or 16 bytes (`fp_readmem_emu()`). The scalar form writes `fdest` and the registers after it that the width fills, all but `f0` and `f1`, and writes none where the load trapped. The pipelined form writes `fdest` from the load pipeline's last stage and moves `m_L` on as its comment says. `pfld.q` takes the instruction trap. @param insn The instruction word. */
  void insn_fldy(std::uint32_t insn);
  /** @brief Executes `pst.d fdest,#const(isrc2)`, with `isrc2` incremented where the instruction asks: stores those of the eight bytes in `fdest` and `fdest + 1` that the pixel mask PSR.PM selects for the pixel size PSR.PS (`fp_writemem_emu()`), and shifts PSR.PM right by the number of pixels in eight bytes. An unaligned address takes a data access trap. @param insn The instruction word. */
  void insn_pstd(std::uint32_t insn);
  /** @brief Executes `ixfr isrc1,fdest`, which copies the bits of an integer register into a single-precision floating-point register and counts as an effect (`Effects()`). @param insn The instruction word. */
  void insn_ixfr(std::uint32_t insn);
  /** @brief Executes `addu isrc1,isrc2,idest`, an unsigned add: PSR.CC and EPSR.OF both say whether bit 31 carried. @param insn The instruction word. */
  void insn_addu(std::uint32_t insn);
  /** @brief Executes `addu #const,isrc2,idest`, which is `insn_addu()` with the sign-extended 16-bit constant in place of `isrc1`. @param insn The instruction word. */
  void insn_addu_imm(std::uint32_t insn);
  /** @brief Executes `adds isrc1,isrc2,idest`, a signed add: EPSR.OF says whether it overflowed, and PSR.CC is set where the true sum of `isrc1` and `isrc2` is negative (`SignedSumNegative()`). @param insn The instruction word. */
  void insn_adds(std::uint32_t insn);
  /** @brief Executes `adds #const,isrc2,idest`, which is `insn_adds()` with the sign-extended 16-bit constant in place of `isrc1`. @param insn The instruction word. */
  void insn_adds_imm(std::uint32_t insn);
  /** @brief Executes `subu isrc1,isrc2,idest`, an unsigned subtraction of `isrc2` from `isrc1`: PSR.CC is set and EPSR.OF cleared where `isrc2` is at most `isrc1`, and the other way round otherwise. @param insn The instruction word. */
  void insn_subu(std::uint32_t insn);
  /** @brief Executes `subu #const,isrc2,idest`, which is `insn_subu()` with the sign-extended 16-bit constant in place of `isrc1`. @param insn The instruction word. */
  void insn_subu_imm(std::uint32_t insn);
  /** @brief Executes `subs isrc1,isrc2,idest`, a signed subtraction of `isrc2` from `isrc1`: EPSR.OF says whether it overflowed, and PSR.CC is set where `isrc2` is greater than `isrc1`. @param insn The instruction word. */
  void insn_subs(std::uint32_t insn);
  /** @brief Executes `subs #const,isrc2,idest`, which is `insn_subs()` with the sign-extended 16-bit constant in place of `isrc1`. @param insn The instruction word. */
  void insn_subs_imm(std::uint32_t insn);
  /** @brief Executes `shl isrc1,isrc2,idest`, which shifts `isrc2` left by the value of `isrc1` modulo 32 (`kShiftCountMask`). @param insn The instruction word. */
  void insn_shl(std::uint32_t insn);
  /** @brief Executes `shl #const,isrc2,idest`, which is `insn_shl()` with the sign-extended 16-bit constant as the count. @param insn The instruction word. */
  void insn_shl_imm(std::uint32_t insn);
  /** @brief Executes `shr isrc1,isrc2,idest`, which shifts `isrc2` right by the value of `isrc1` modulo 32 (`kShiftCountMask`), filling with zeros, and keeps that count in PSR.SC for `shrd`. @param insn The instruction word. */
  void insn_shr(std::uint32_t insn);
  /** @brief Executes `shr #const,isrc2,idest`, which is `insn_shr()` with the sign-extended 16-bit constant as the count. @param insn The instruction word. */
  void insn_shr_imm(std::uint32_t insn);
  /** @brief Executes `shra isrc1,isrc2,idest`, which shifts `isrc2` right by the value of `isrc1` modulo 32 (`kShiftCountMask`), filling with its sign bit. @param insn The instruction word. */
  void insn_shra(std::uint32_t insn);
  /** @brief Executes `shra #const,isrc2,idest`, which is `insn_shra()` with the sign-extended 16-bit constant as the count. @param insn The instruction word. */
  void insn_shra_imm(std::uint32_t insn);
  /** @brief Executes `shrd isrc1,isrc2,idest`, which writes the low 32 bits of the 64-bit value `isrc1:isrc2` shifted right by PSR.SC. @param insn The instruction word. */
  void insn_shrd(std::uint32_t insn);
  /** @brief Executes `and isrc1,isrc2,idest`; PSR.CC is set where the result is `0`. @param insn The instruction word. */
  void insn_and(std::uint32_t insn);
  /** @brief Executes `and #const,isrc2,idest` with the zero-extended 16-bit constant; PSR.CC is set where the result is `0`. @param insn The instruction word. */
  void insn_and_imm(std::uint32_t insn);
  /** @brief Executes `andh #const,isrc2,idest` with the 16-bit constant in the high half and zeros below; PSR.CC is set where the result is `0`. @param insn The instruction word. */
  void insn_andh_imm(std::uint32_t insn);
  /** @brief Executes `andnot isrc1,isrc2,idest`, which keeps the bits of `isrc2` that `isrc1` has clear; PSR.CC is set where the result is `0`. @param insn The instruction word. */
  void insn_andnot(std::uint32_t insn);
  /** @brief Executes `andnot #const,isrc2,idest` with the zero-extended 16-bit constant; PSR.CC is set where the result is `0`. @param insn The instruction word. */
  void insn_andnot_imm(std::uint32_t insn);
  /** @brief Executes `andnoth #const,isrc2,idest` with the 16-bit constant in the high half and zeros below; PSR.CC is set where the result is `0`. @param insn The instruction word. */
  void insn_andnoth_imm(std::uint32_t insn);
  /** @brief Executes `or isrc1,isrc2,idest`; PSR.CC is set where the result is `0`. @param insn The instruction word. */
  void insn_or(std::uint32_t insn);
  /** @brief Executes `or #const,isrc2,idest` with the zero-extended 16-bit constant; PSR.CC is set where the result is `0`. @param insn The instruction word. */
  void insn_or_imm(std::uint32_t insn);
  /** @brief Executes `orh #const,isrc2,idest` with the 16-bit constant in the high half and zeros below; PSR.CC is set where the result is `0`. @param insn The instruction word. */
  void insn_orh_imm(std::uint32_t insn);
  /** @brief Executes `xor isrc1,isrc2,idest`; PSR.CC is set where the result is `0`. @param insn The instruction word. */
  void insn_xor(std::uint32_t insn);
  /** @brief Executes `xor #const,isrc2,idest` with the zero-extended 16-bit constant; PSR.CC is set where the result is `0`. @param insn The instruction word. */
  void insn_xor_imm(std::uint32_t insn);
  /** @brief Executes `xorh #const,isrc2,idest` with the 16-bit constant in the high half and zeros below; PSR.CC is set where the result is `0`. @param insn The instruction word. */
  void insn_xorh_imm(std::uint32_t insn);
  /** @brief Executes `trap isrc1,isrc2,idest`: sets PSR.IT, notes `I860Fault::kTrapInstruction` (`RaiseFault()`) and makes the trap pending (`TRAP_NORMAL`). @param insn The instruction word; unused. */
  void insn_trap(std::uint32_t insn);
  /** @brief Executes `intovr`: where EPSR.OF is set, it sets PSR.IT, notes `I860Fault::kOverflow` (`RaiseFault()`) and makes the trap pending, and otherwise it does nothing. @param insn The instruction word; unused. */
  void insn_intovr(std::uint32_t insn);
  /** @brief Executes `bte isrc1,isrc2,sbroff`, which branches by the split 16-bit offset where `isrc1` equals `isrc2` and goes on to the next instruction otherwise, without a delay slot. @param insn The instruction word. */
  void insn_bte(std::uint32_t insn);
  /** @brief Executes `bte #const5,isrc2,sbroff`, which is `insn_bte()` with the zero-extended 5-bit constant in place of `isrc1`. @param insn The instruction word. */
  void insn_bte_imm(std::uint32_t insn);
  /** @brief Executes `btne isrc1,isrc2,sbroff`, which branches as `insn_bte()` does where `isrc1` differs from `isrc2`. @param insn The instruction word. */
  void insn_btne(std::uint32_t insn);
  /** @brief Executes `btne #const5,isrc2,sbroff`, which is `insn_btne()` with the zero-extended 5-bit constant in place of `isrc1`. @param insn The instruction word. */
  void insn_btne_imm(std::uint32_t insn);
  /** @brief Executes `bc lbroff`, which branches by the 26-bit offset where PSR.CC is set, or in a dual-instruction pair where the condition code its compare saved is (`m_DimCc`), without a delay slot. @param insn The instruction word. */
  void insn_bc(std::uint32_t insn);
  /** @brief Executes `bnc lbroff`, which branches as `insn_bc()` does where that condition code is clear. @param insn The instruction word. */
  void insn_bnc(std::uint32_t insn);
  /** @brief Executes `bc.t lbroff`: where PSR.CC is set it executes the delay slot (`ExecuteDelaySlot()`) and branches by the 26-bit offset, and otherwise it skips the delay slot (`DelayNotTakenOffset()`). A trap in the delay slot is taken there (`TRAP_IN_DELAY_SLOT`). @param insn The instruction word. */
  void insn_bct(std::uint32_t insn);
  /** @brief Executes `bnc.t lbroff`, which is `insn_bct()` for PSR.CC clear. @param insn The instruction word. */
  void insn_bnct(std::uint32_t insn);
  /** @brief Executes `call lbroff`: executes the delay slot (`ExecuteDelaySlot()`), sets `r1` to the return address (`DelayReturnOffset()`) and branches by the 26-bit offset. A trap in the delay slot is taken there, before `r1` is set. @param insn The instruction word. */
  void insn_call(std::uint32_t insn);
  /** @brief Executes `br lbroff`: executes the delay slot (`ExecuteDelaySlot()`) and branches by the 26-bit offset. A trap in the delay slot is taken there. @param insn The instruction word. */
  void insn_br(std::uint32_t insn);
  /** @brief Executes `bri isrc1`: clears the trap bits of `psr`, executes the delay slot and jumps to the value `isrc1` had before it. Where `psr` had a trap bit set, it also restores PSR.U and PSR.IM from PSR.PU and PSR.PIM and the dual-instruction state (`ReturnFromTrap()`). In the dual-instruction mode with a trap pending it does nothing beyond clearing the trap bits. @param insn The instruction word. */
  void insn_bri(std::uint32_t insn);
  /** @brief Executes `calli isrc1`: sets `r1` to the return address (`DelayReturnOffset()`), executes the delay slot and jumps to the value `isrc1` had before it. A trap in the delay slot sets `r1` to that value and is taken there. @param insn The instruction word. */
  void insn_calli(std::uint32_t insn);
  /** @brief Executes `bla isrc1,isrc2,sbroff`: adds `isrc1` to `isrc2`, executes the delay slot, branches by the split 16-bit offset where PSR.LCC was set and skips the delay slot otherwise, and sets PSR.LCC to whether the true sum of `isrc1` and `isrc2` was `0` or more (`SignedSumNegative()`). With `isrc1` the same register as `isrc2` it warns on standard error and does nothing. @param insn The instruction word. */
  void insn_bla(std::uint32_t insn);
  /** @brief Executes `flush #const(isrc2)`, with `isrc2` set to the 16-byte aligned address where the instruction asks for the increment. It flushes nothing, as the data cache is not emulated. @param insn The instruction word. */
  void insn_flush(std::uint32_t insn);
  /** @brief Executes `fmul.ss`, `fmul.sd`, `fmul.dd`, their pipelined forms and `pfmul3.dd`: the scalar form writes the product to `fdest`, and the pipelined form writes `fdest` from the multiplier pipeline's last stage and moves `m_M` on as its comment says. `.ds`, and `pfmul3` with any precision but `.dd`, take the instruction trap. @param insn The instruction word. */
  void insn_fmul(std::uint32_t insn);
  /** @brief Executes `fmlow.dd`, which multiplies the two registers' 53-bit mantissas and writes bits 0 to 52 of their 106-bit product to bits 0 to 52 of `fdest`, its bit 105 to bit 53, and the product of the signs to bit 63, one of the 10 bits section 8.2.2 of Intel's 240875-001 leaves undefined. A mantissa is `1.f` where the exponent field is not zero and `0.f` where it is, which gives the low 53 bits of the integer product for integers in the registers' low-order parts, as that section states. Any precision but `.dd` takes the instruction trap. @param insn The instruction word. */
  void insn_fmlow(std::uint32_t insn);
  /** @brief Executes `fadd` and `fsub` in `.ss`, `.sd` and `.dd`, and their pipelined forms: the scalar form writes the result to `fdest`, and the pipelined form reads the adder pipeline's last stage for a source that is `fdest`, writes `fdest` from it and moves `m_A` on as its comment says. `.ds` takes the instruction trap. @param insn The instruction word. */
  void insn_fadd_sub(std::uint32_t insn);
  /** @brief Executes the dual operations `pfam`, `pfsm`, `pfmam` and `pfmsm`, a multiply and an add or subtract in one, whose operands and loads of `m_KR`, `m_KI` and `m_T` the entry of `src_opers` for the data path control in the instruction's low four bits chooses. It writes `fdest` from the adder's last stage for `pfam` and `pfsm` and from the multiplier's for the others, and moves both pipelines on. `.ds` takes the instruction trap. @param insn The instruction word. */
  void insn_dualop(std::uint32_t insn);
  /** @brief Executes `frcp` in `.ss`, `.sd` and `.dd`, an approximate reciprocal of `fsrc2` worked out from its high mantissa bits and cut to them. A source of `0` leaves `fdest` as it is, as the source exception trap is not raised. @param insn The instruction word. */
  void insn_frcp(std::uint32_t insn);
  /** @brief Executes `frsqr` in `.ss`, `.sd` and `.dd`, an approximate reciprocal square root of `fsrc2` worked out as `insn_frcp()` works out its reciprocal. A source of `0` or below leaves `fdest` as it is, and `.ds` takes the instruction trap. @param insn The instruction word. */
  void insn_frsqr(std::uint32_t insn);
  /** @brief Executes `fxfr fsrc1,idest`, which copies the bits of a single-precision register into an integer register. @param insn The instruction word. */
  void insn_fxfr(std::uint32_t insn);
  /** @brief Executes `fix` and `pfix` in `.ss`, `.sd` and `.dd`, both as the scalar form: converts `fsrc1` to a 32-bit integer with the rounding mode in `fsr` (to nearest, down, up or toward zero) and writes it to `fdest` (`WriteConvertedInteger()`). @param insn The instruction word. */
  void insn_fix(std::uint32_t insn);
  /** @brief Executes `ftrunc` and `pftrunc` in `.sd` and `.dd`: the scalar form converts `fsrc1` to a 32-bit integer, cutting off its fraction, and writes it to `fdest` as `insn_fix()` does (`WriteConvertedInteger()`); the pipelined form warns on standard error and writes `0` to `fdest`. `.ss` and `.ds` take the instruction trap. @param insn The instruction word. */
  void insn_ftrunc(std::uint32_t insn);
  /**
   * @brief Writes the integer a conversion gives into the low 32 bits of a register, as `insn_fix()` and `insn_ftrunc()`
   *        do.
   *
   * A source that is not finite gives the most negative integer and sets FSR.SE, the source exception, and clears
   * FSR.AO. A finite source whose integral part does not fit a signed 32-bit integer gives the most negative integer and
   * sets FSR.AO, the adder's overflow, and clears FSR.SE, as section 8.3.3 of Intel's programmer's reference (240875-001)
   * says. A source that converts clears both. Either exception, with FSR.FTE set, also sets PSR.FT and takes the trap at
   * the conversion itself, where a real i860 takes the overflow's trap on the next floating-point instruction (section
   * 9.3.2). The range is checked before the cast, which C++ leaves undefined for such a value.
   *
   * @param fdest The register, which gets the integer's bits as a single-precision write (`set_fregval_s()`).
   * @param source The value converted, in double precision.
   * @param integral Its integral part, as the conversion's rounding gives it.
   */
  void WriteConvertedInteger(std::uint32_t fdest, double source, double integral);
  /** @brief Executes `famov` in `.ss`, `.sd`, `.ds` and `.dd`, and its pipelined form, which copies `fsrc1` in the result's precision: the scalar form to `fdest`, the pipelined one through the adder pipeline as `insn_fadd_sub()` does. @param insn The instruction word. */
  void insn_famov(std::uint32_t insn);
  /** @brief Executes `fiadd` and `fisub` in `.ss` and `.dd`, and their pipelined forms, which add or subtract the registers' bits as 32-bit or 64-bit integers: the scalar form writes `fdest`, and the pipelined form writes `fdest` from the graphics pipeline's stage and puts its result there. `.sd` and `.ds` take the instruction trap. @param insn The instruction word. */
  void insn_fiadd_sub(std::uint32_t insn);
  /** @brief Executes `pfgt`, `pfle` and `pfeq` in `.ss` and `.dd`: sets PSR.CC from the comparison, where `pfle` sets it unless `fsrc1` is at most `fsrc2`, keeps the condition code from before for a dual-instruction pair's core instruction (`m_DimCc`, `m_DimCcValid`), and writes `fdest` from the adder pipeline's last stage as `m_A`'s comment says. @param insn The instruction word. */
  void insn_fcmp(std::uint32_t insn);
  /** @brief Executes `fzchkl` and `fzchks`, and their pipelined forms: compares the two registers as two 32-bit or four 16-bit unsigned pixels, keeps the smaller of each pair, shifts PSR.PM right and records in its high bits where `fsrc2`'s pixel was the smaller or equal one, and clears `m_merge`. The scalar form writes `fdest`, and the pipelined form goes through the graphics pipeline as `insn_fiadd_sub()` does. Any precision but `.dd` takes the instruction trap. @param insn The instruction word. */
  void insn_fzchk(std::uint32_t insn);
  /** @brief Executes `form.dd` and `pform.dd`, which OR `m_merge` into the bits of `fsrc1` and clear it: the scalar form writes `fdest`, and the pipelined form goes through the graphics pipeline as `insn_fiadd_sub()` does. Any precision but `.dd` takes the instruction trap. @param insn The instruction word. */
  void insn_form(std::uint32_t insn);
  /** @brief Executes `faddp` and `pfaddp`, which add the two registers' bits as 64-bit integers and gather in `m_merge` the bits of the sum that the pixel size PSR.PS selects: the scalar form writes `fdest`, and the pipelined form goes through the graphics pipeline as `insn_fiadd_sub()` does. @param insn The instruction word. */
  void insn_faddp(std::uint32_t insn);
  /** @brief Executes `faddz` and `pfaddz`, which are `insn_faddp()` for 16-bit depth values: `m_merge` gathers the high 16 bits of each 32-bit half of the sum. @param insn The instruction word. */
  void insn_faddz(std::uint32_t insn);
  /**
   * @brief Executes one instruction through its entry in `decode_tbl`, unless the fetch of its pair trapped
   *        (`m_exiting_ifetch`). Every entry executes something, so this is one load and one call. Every instruction
   *        comes through it, so it is inline in the decoder.
   * @param insn The instruction word.
   */
  inline void decode_exec(std::uint32_t insn);
  /** @brief Executes an instruction of the floating-point escape format through `fp_decode_tbl`, which counts as an effect (`Effects()`), and one of the core escape format through `core_esc_decode_tbl`. An instruction neither table knows takes the instruction trap (`unrecog_opcode()`). @param insn The instruction word. */
  void decode_escape(std::uint32_t insn);
  /** @brief Reads a single-precision register. @param fr Its number, from `0` to `31`. @return Its value; `f0` and `f1` give `0`. */
  float get_fregval_s(int fr);
  /** @brief Reads a double-precision register pair. @param fr The pair's even number, from `0` to `30`. @return The value of `fr` and `fr + 1`; the pair `f0` and `f1` gives `0`. */
  double get_fregval_d(int fr);
  /** @brief Writes a single-precision register and notes the write for a fault's snapshot (`NoteFloatWrite()`). `f0` and `f1` take `0` and note nothing. @param fr Its number, from `0` to `31`. @param s The value. */
  void set_fregval_s(int fr, float s);
  /** @brief Writes a double-precision register pair and notes the write for a fault's snapshot (`NoteFloatWrite()`). The pair `f0` and `f1` takes `0` and notes nothing. @param fr The pair's even number, from `0` to `30`. @param d The value. */
  void set_fregval_d(int fr, double d);
  /** @brief Gives the aligned instruction pair `pc` lies in, from the instruction cache or, where the cache does not hold it, from `fetch_pair()`. Every cycle calls it, so the cache's answer is inline. @param pc The virtual address. @return The pair, the instruction at the lower address in the low 32 bits. */
  inline std::uint64_t ifetch64(std::uint32_t pc);
  /**
   * @brief Fetches the aligned pair `pc` lies in through the bus and keeps it in the instruction cache, which counts as an
   *        effect (`Effects()`).
   *
   * With translation on, a fetch the page tables refuse sets `m_exiting_ifetch` and keeps nothing. With DIRBASE.CS8 set
   * the pair comes byte by byte through `Bus::ReadCs8()`, and otherwise as one big-endian `Bus::Read64()`.
   *
   * @param pc The virtual address.
   * @return The pair, the instruction at the lower address in the low 32 bits, or a filler where the fetch trapped, which
   *         nothing executes, as `decode_exec()` skips every instruction while `m_exiting_ifetch` is set.
   */
  std::uint64_t fetch_pair(std::uint32_t pc);
  /** @brief Gives the instruction at `pc` (`ifetch64()`). @param pc The virtual address. @return The 32-bit instruction word. */
  std::uint32_t ifetch(std::uint32_t pc);
  /**
   * @brief Translates a virtual address through the translation cache, and walks the page tables (`translate_by_walk()`)
   *        where the cache cannot answer, as `Translation` says. Every load and store calls it, so the cache's answer is
   *        inline.
   * @param vaddr The virtual address.
   * @param is_dataref `1` for a load or a store, `0` for an instruction fetch.
   * @param is_write `1` for a store, `0` for a load or a fetch.
   * @param host Set to the page's host memory and its layout where the bus offers the page in place (`OfferedPage()`), and
   *        to no memory where it does not or the access traps.
   * @return The physical address, or `0` where the walk trapped, with PSR.DAT or PSR.IAT and `m_pending_trap` set.
   */
  inline std::uint32_t get_address_translation(std::uint32_t vaddr, int is_dataref, int is_write, HostPage &host);
  /**
   * @brief Gives a physical page's host memory with translation off, from the translation cache, which asks the bus
   *        (`OfferedPage()`) only for a page it does not hold, as `Translation` says. Every load and store with
   *        translation off calls it, so it is inline.
   * @param paddr The physical address.
   * @param host Set to the page's host memory and its layout where the bus offers the page in place, and to no memory
   *        where it does not.
   */
  inline void get_physical_page(std::uint32_t paddr, HostPage &host);
  /**
   * @brief Walks the page tables for an access the translation cache does not answer, which counts as an effect
   *        (`Effects()`), and keeps in the cache what the walk allows: a refused access drops the page's entry, and one
   *        that finds another physical page starts the entry anew.
   * @param vaddr The virtual address.
   * @param is_dataref `1` for a load or a store, `0` for an instruction fetch.
   * @param is_write `1` for a store, `0` for a load or a fetch.
   * @param kind The access's `TranslationKind()`, whose bit the entry gains.
   * @return The physical address, or `0` where the walk trapped.
   */
  std::uint32_t translate_by_walk(std::uint32_t vaddr, int is_dataref, int is_write, std::uint32_t kind);
  /**
   * @brief Walks the two-level page tables from `dirbase`, which an assertion checks is done only with translation on
   *        (DIRBASE.ATE).
   *
   * An entry that is not present, a user access to a supervisor page, and a store to a read-only page in user mode or
   * under EPSR.WP take a data access trap (PSR.DAT), or an instruction access trap (PSR.IAT) for a fetch. Otherwise the
   * walk sets the accessed bit of the directory entry and the table entry, and a store to a page whose dirty bit is clear
   * then takes a data access trap.
   *
   * @param vaddr The virtual address.
   * @param is_dataref `1` for a load or a store, `0` for an instruction fetch.
   * @param is_write `1` for a store, `0` for a load or a fetch.
   * @param translated Set to `true` where the walk gives an address, and to `false` where it traps.
   * @return The physical address, or `0` where the walk trapped.
   */
  std::uint32_t walk_page_tables(std::uint32_t vaddr, int is_dataref, int is_write, bool &translated);
  /**
   * @brief Loads an integer of 1, 2 or 4 bytes, as `ld.b`, `ld.s` and `ld.l` do.
   *
   * With translation on (DIRBASE.ATE) the address goes through `get_address_translation()`, and a load the page tables
   * refuse sets `m_exiting_readmem` to `kIntegerLoadFault`. With translation off the page comes from
   * `get_physical_page()`. A load whose address, rounded down to its width, matches `db`
   * while PSR.BR is set takes a data access trap. An aligned load from a page the bus offers in place is read there, and
   * every other load goes through `m_program`, which counts as an effect (`Effects()`) where the bus offers no page there.
   *
   * @param addr The virtual address, or the physical one with translation off.
   * @param size The width in bytes: `1`, `2` or `4`; any other fails an assertion.
   * @return The value, zero-extended, in the byte order EPSR.BE chooses, or `0` where the load trapped.
   */
  std::uint32_t readmemi_emu(std::uint32_t addr, int size);
  /**
   * @brief Gives a single-precision operand of a dual operation (`insn_dualop()`).
   * @param insn The instruction word, for its `fsrc1` and `fsrc2`.
   * @param optype One of the operand kinds `OP_SRC1`, `OP_SRC2`, `OP_KI`, `OP_KR`, `OP_T`, `OP_MPIPE` and `OP_APIPE` of
   *        `i860dec.hxx`, with `FLAGM` ignored; any other fails an assertion.
   * @return The register's, the special register's or the pipeline's value, for `OP_MPIPE` the multiplier's third stage
   *         and for `OP_APIPE` the adder's.
   */
  float get_fval_from_optype_s(std::uint32_t insn, int optype);
  /**
   * @brief Gives a double-precision operand of a dual operation (`insn_dualop()`).
   * @param insn The instruction word, for its `fsrc1` and `fsrc2`.
   * @param optype One of the operand kinds as `get_fval_from_optype_s()` takes them.
   * @return The register's, the special register's or the pipeline's value, for `OP_MPIPE` the multiplier's second
   *         stage, its last for a double-precision source, and for `OP_APIPE` the adder's third.
   */
  double get_fval_from_optype_d(std::uint32_t insn, int optype);

  /** @brief A pointer to one MAME instruction implementation, a member of the core. */
  typedef void (NdI860::*insn_func)(std::uint32_t);
  /**
   * @brief A plain function that executes one instruction on a core: what a decode table holds.
   *
   * A plain pointer is called with one load and one branch, where a pointer to a member also has to be adjusted and
   * tested for a virtual function first. Every instruction is called through one (`decode_exec()`).
   */
  typedef void (*insn_exec_func)(NdI860 &core, std::uint32_t insn);
  /**
   * @brief Calls the member `Implementation` on `core`: the plain function a decode table holds for it.
   * @tparam Implementation The instruction's implementation.
   * @param core The core that executes it.
   * @param insn The instruction word.
   */
  template <insn_func Implementation>
  static void Execute(NdI860 &core, std::uint32_t insn) {
    (core.*Implementation)(insn);
  }
  /** @brief One decode table entry. */
  struct decode_tbl_t {
    insn_exec_func insn_exec;  ///< What executes the instruction (`Execute()`), or `nullptr` in a second-level table for a code the i860 lacks.
    char flags;                ///< `DEC_DECODED` where `insn_exec` is the instruction's own implementation, `DEC_MORE` where it decodes on into a second-level table (`decode_escape()`), and `0` for a code the i860 lacks.
  };
  /// The first decode table, with an entry for each value of an instruction's six primary opcode bits, each of which executes something: the instruction's implementation with `DEC_DECODED`, `decode_escape()` with `DEC_MORE` for the floating-point and the core escape formats, and the instruction trap (`insn_unknown()`) with `0` for an opcode the i860 lacks.
  static const decode_tbl_t decode_tbl[64];
  /// The core escape format's table, by the instruction's low three bits: `calli` and `intovr` have an entry, and `lock`, `unlock` and the codes the i860 lacks have none and take the instruction trap.
  static const decode_tbl_t core_esc_decode_tbl[8];
  /// The floating-point escape format's table, by the instruction's low seven bits, its extended opcode: the floating-point and graphics instructions, and no entry for a code the i860 lacks, which takes the instruction trap.
  static const decode_tbl_t fp_decode_tbl[128];
  /**
   * @brief What executes an instruction: its entry in `decode_tbl`, by its primary opcode. `decode_exec()` and
   *        `fetch_pair()` call it, so it is inline in the decoder.
   * @param insn The instruction word.
   * @return The entry's function, which is never `nullptr`.
   */
  [[nodiscard]] static inline insn_exec_func PrimaryHandler(std::uint32_t insn);
  /**
   * @brief One instruction cache entry's pair, decoded: what executes each of its instructions, and which form of
   *        `StepPair()` the pair may take.
   *
   * `fetch_pair()` decodes the pair into the entry of `m_DecodedPairs` beside the one it fills in the instruction
   * cache, so an entry holds the decoding of exactly the pair the instruction cache holds at its index, and only while
   * `m_InstructionCacheAddress` names a pair there. A store over code therefore leaves both as they are, and the core
   * goes on executing what it fetched, as it does from the instruction cache alone, until a write of `dirbase` with
   * ITI empties the cache or the entry is fetched anew.
   */
  struct DecodedPair {
    insn_exec_func low = nullptr;   ///< What executes the instruction at the lower address (`decode_tbl`); `nullptr` while the entry holds no pair.
    insn_exec_func high = nullptr;  ///< What executes the instruction at the higher address; `nullptr` while the entry holds no pair.
    PairKind kind = PairKind::kGeneral;  ///< Which form of `StepPair()` the pair may take (`KindOfPair()`); `PairKind::kGeneral` while the entry holds no pair.
  };
  /// The decoded pairs, one beside each instruction cache entry (`DecodedPair`); every entry holds none at the start.
  std::array<DecodedPair, kInstructionCacheEntries> m_DecodedPairs{};
  /// Whether `RunCycles()` lets plain and dual pairs take their decoded form (`UseDecodedPairs()`): `true` from construction, and `Reset()` leaves it as it is.
  bool m_UseDecodedPairs = true;
  /// Whether `RunCycles()` runs plain and dual pairs through `m_Translator` (`UseTranslation()`): `true` from construction where the translator has code memory, `false` elsewhere. `Reset()` leaves it as it is.
  bool m_UseTranslation = false;
  // NOLINTEND(cppcoreguidelines-avoid-c-arrays,cppcoreguidelines-avoid-magic-numbers,cppcoreguidelines-pro-bounds-constant-array-index,cppcoreguidelines-pro-type-union-access,cppcoreguidelines-use-default-member-init,cppcoreguidelines-use-enum-class,cert-int09-c)
};

}  // namespace prvsly::dimension

#endif  // PRVSLY_EMULATOR_DIMENSION_I860_HPP_
