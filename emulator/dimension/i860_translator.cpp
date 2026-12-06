/**
 * @file i860_translator.cpp
 * @brief How `I860Translator` forms a block, writes its AArch64 code and runs it: see `i860_translator.hpp`.
 *
 * A block's code keeps what it reaches in the callee-saved registers `x19` to `x28` (`Context`) and works in the
 * scratch registers `x9` to `x16`, which every handler call may change. It keeps no i860 register in a host register:
 * each instruction loads its sources from `m_iregs` or `m_frg` and stores its result there, so a handler finds every
 * register where the interpreter keeps it.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/dimension/i860_translator.hpp"

#include <bit>
#include <cstddef>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

namespace prvsly::dimension {

namespace {

/// What executes an instruction, as the decoder's tables hold it: the type of `NdI860::insn_exec_func`.
using Handler = void (*)(NdI860 &, std::uint32_t);

/// `x19`: the core (`I860Translator::Context::core`).
constexpr A64Register kCore = 19;
/// `x20`: `m_iregs`, the base of every field the code reaches at an offset (`Layout`).
constexpr A64Register kFields = 20;
/// `x21`: `m_PairHistory`.
constexpr A64Register kHistory = 21;
/// `x22`: `m_CyclesRun - m_PairsRecorded`.
constexpr A64Register kCyclesOffset = 22;
/// `x23`: `m_RaisedFaults`.
constexpr A64Register kRaisedFaults = 23;
/// `x24`: the value of `m_PairsRecorded` at which the batch has no cycle left.
constexpr A64Register kLimit = 24;
/// `x25`: the running `m_PairsRecorded`.
constexpr A64Register kPairs = 25;
/// `x26`: the translator's `m_Dropped`.
constexpr A64Register kDropped = 26;
/// `x27`: `m_PairsRecorded`.
constexpr A64Register kPairsRecorded = 27;
/// `x28`: `m_CyclesRun`.
constexpr A64Register kCyclesRun = 28;
/// `w9`: the first source of an instruction, and scratch.
constexpr A64Register kFirst = 9;
/// `w10`: the second source.
constexpr A64Register kSecond = 10;
/// `w11`: the result.
constexpr A64Register kResult = 11;
/// `w12`: a control register being changed.
constexpr A64Register kControl = 12;
/// `w13`: the new PSR.CC.
constexpr A64Register kCcBit = 13;
/// `w14`: the new EPSR.OF.
constexpr A64Register kOfBit = 14;
/// `x15`: the result the graphics pipeline hands on to a pipelined `fiadd` or `fisub`'s destination.
constexpr A64Register kHandedOn = 15;
/// `x16`: the function a call goes to, and the address of a floating-point register's writer (`m_FloatWrites`).
constexpr A64Register kCallee = 16;
/// `x0`: a call's first argument, and the block's `Context`.
constexpr A64Register kArgument0 = 0;
/// `w1`: a call's second argument.
constexpr A64Register kArgument1 = 1;
/// `w2`: a call's third argument.
constexpr A64Register kArgument2 = 2;

/// The bytes of a block's frame: `96`, the frame record and the ten registers `x19` to `x28`.
constexpr std::uint32_t kFrameBytes = 96;
/// Where in the frame `x19` and `x20` lie, the first pair of saved registers: `16`, above the frame record.
constexpr std::uint32_t kSavedRegisters = 16;
/// The bytes of two `x` registers, the step from one saved pair to the next: `16`.
constexpr std::uint32_t kRegisterPairBytes = 16;
/// How many pairs of callee-saved registers a block saves and loads: `5`, `x19` to `x28`.
constexpr std::uint32_t kRegisterPairs = 5;
/// The zero words before each block: `4`, as a sanitizer that checks a call through a function pointer reads the eight
/// bytes before the function.
constexpr std::size_t kPaddingWords = 4;

/// The bit at which an i860 instruction's primary opcode begins: `26`.
constexpr unsigned kOpcodeShift = 26;
/// The mask of the primary opcode after the shift: `0x3f`.
constexpr std::uint32_t kOpcodeMask = 0x3FU;
/// The bit at which `src1`, or a branch's five-bit constant, begins: `11`.
constexpr unsigned kSource1Shift = 11;
/// The bit at which `src2` begins: `21`.
constexpr unsigned kSource2Shift = 21;
/// The bit at which `dest` begins: `16`.
constexpr unsigned kDestinationShift = 16;
/// The mask of a register number after its shift: `0x1f`.
constexpr std::uint32_t kRegisterMask = 0x1FU;
/// The mask of a 16-bit constant: `0xffff`.
constexpr std::uint32_t kImmediateMask = 0xFFFFU;
/// The sign bit of a 16-bit constant: `0x8000`.
constexpr std::uint32_t kImmediateSign = 0x8000U;
/// What `orh` shifts its constant by: `16`.
constexpr unsigned kHighHalfShift = 16;
/// The mask of the shift count `shl` takes: `0x1f`.
constexpr std::uint32_t kShiftCountMask = 0x1FU;
/// The bits of a short branch offset's high part, at bits 16 to 20 of the instruction, after a shift right by `5`: `0xf800`.
constexpr std::uint32_t kShortOffsetHigh = 0xF800U;
/// The bit the short offset's high part moves down by: `5`.
constexpr unsigned kShortOffsetHighShift = 5;
/// The bits of a short branch offset's low part, at bits 0 to 10: `0x7ff`.
constexpr std::uint32_t kShortOffsetLow = 0x7FFU;
/// The bits of a long branch offset: `0x3ffffff`.
constexpr std::uint32_t kLongOffsetMask = 0x3FFFFFFU;
/// The sign bit of a long branch offset: `0x2000000`.
constexpr std::uint32_t kLongOffsetSign = 0x2000000U;
/// The bytes of an instruction, by which an offset counts and a branch's target begins after it: `4`.
constexpr std::uint32_t kInstructionBytes = 4;
/// The bits of a word, by which a pair's high instruction lies above its low one in the cache: `32`.
constexpr unsigned kWordBits = static_cast<unsigned>(std::numeric_limits<std::uint32_t>::digits);
/// The bytes of an aligned pair: `8`.
constexpr std::uint32_t kPairBytes = 8;
/// The bits of a pair's address below its alignment: `7`.
constexpr std::uint32_t kPairAlignment = 7;
/// PSR.CC's bit: `2`.
constexpr std::uint32_t kPsrCcBit = 2;
/// EPSR.OF's bit: `24`.
constexpr std::uint32_t kEpsrOfBit = 24;
/// The largest offset a `ldr w` or `str w` reaches: `16380`.
constexpr std::uintptr_t kLargestWordOffset = 16380;
/// The largest offset a `strb` reaches: `4095`.
constexpr std::uintptr_t kLargestByteOffset = 4095;
/// The largest offset a `ldr x` or `str x` reaches: `32760`.
constexpr std::uintptr_t kLargestDoubleOffset = 32760;
/// The bits of `m_PairsRecorded` that name the place in `m_PairHistory`: `6`, as the ring holds `kI860PairHistory`.
constexpr std::uint32_t kHistoryIndexBits = static_cast<std::uint32_t>(std::countr_zero(kI860PairHistory));
static_assert(sizeof(I860Pair) == 3 * sizeof(std::uint32_t), "the code finds a history entry at three words per place");

/** @brief The i860 opcodes the translator tells apart, by their primary opcode (`insn >> 26`). */
enum Opcode : std::uint32_t {  // NOLINT(cppcoreguidelines-use-enum-class): its values are compared with the raw opcode field of an instruction.
  kOpUnknown06 = 0x06,             ///< An opcode the i860 lacks, which traps.
  kOpStoreControl = 0x0E,          ///< `st.c`, which may change the PSR, `dirbase` and the instruction cache.
  kOpBranchIndirect = 0x10,        ///< `bri`.
  kOpFloating = 0x12,              ///< The floating-point escape, whose low seven bits name the instruction (`kFloatOpcodeMask`).
  kOpTrap = 0x11,                  ///< `trap`.
  kOpCoreEscape = 0x13,            ///< The core escape: `calli`, `intovr`, `lock`, `unlock`.
  kOpBranchNotEqual = 0x14,        ///< `btne isrc1, isrc2, sbroff`.
  kOpBranchNotEqualConst = 0x15,   ///< `btne #const5, isrc2, sbroff`.
  kOpBranchEqual = 0x16,           ///< `bte isrc1, isrc2, sbroff`.
  kOpBranchEqualConst = 0x17,      ///< `bte #const5, isrc2, sbroff`.
  kOpBranch = 0x1A,                ///< `br`.
  kOpCall = 0x1B,                  ///< `call`.
  kOpBranchCc = 0x1C,              ///< `bc`.
  kOpBranchCcDelayed = 0x1D,       ///< `bc.t`.
  kOpBranchNotCc = 0x1E,           ///< `bnc`.
  kOpBranchNotCcDelayed = 0x1F,    ///< `bnc.t`.
  kOpAddUnsigned = 0x20,           ///< `addu isrc1, isrc2, idest`.
  kOpAddUnsignedConst = 0x21,      ///< `addu #const, isrc2, idest`.
  kOpSubtractUnsigned = 0x22,      ///< `subu isrc1, isrc2, idest`.
  kOpSubtractUnsignedConst = 0x23,  ///< `subu #const, isrc2, idest`.
  kOpSubtractSigned = 0x26,        ///< `subs isrc1, isrc2, idest`.
  kOpSubtractSignedConst = 0x27,   ///< `subs #const, isrc2, idest`.
  kOpShiftLeft = 0x28,             ///< `shl isrc1, isrc2, idest`.
  kOpShiftLeftConst = 0x29,        ///< `shl #const, isrc2, idest`.
  kOpBranchLoopAdd = 0x2D,         ///< `bla`.
  kOpAnd = 0x30,                   ///< `and isrc1, isrc2, idest`.
  kOpAndConst = 0x31,              ///< `and #const, isrc2, idest`.
  kOpUnknown32 = 0x32,             ///< An opcode the i860 lacks.
  kOpUnknown36 = 0x36,             ///< An opcode the i860 lacks.
  kOpOr = 0x38,                    ///< `or isrc1, isrc2, idest`.
  kOpOrConst = 0x39,               ///< `or #const, isrc2, idest`.
  kOpUnknown3A = 0x3A,             ///< An opcode the i860 lacks.
  kOpOrHigh = 0x3B,                ///< `orh #const, isrc2, idest`.
  kOpUnknown3E = 0x3E,             ///< An opcode the i860 lacks.
};

/** @brief How the code executes an instruction. */
enum class Treatment : std::uint8_t {
  kCall,          ///< It calls the instruction's handler, after which the cycle goes on.
  kEnding,        ///< It calls the handler, and the block ends after the cycle: the handler may leave the fall-through path or change what the block assumes.
  kInline,        ///< Integer arithmetic, written out.
  kBranch,        ///< A branch without a delay slot, written out; it ends its cycle.
  kFloatInteger,  ///< `fiadd` or `fisub` in a form `IsInlineFloatInteger()` accepts, written out.
};

/// The bits of a floating-point instruction that name it within the escape: the low seven, `0x7f`.
constexpr std::uint32_t kFloatOpcodeMask = 0x7FU;
/// `fiadd` and `pfiadd` in either precision, by those bits: `0x49`.
constexpr std::uint32_t kFloatIntegerAdd = 0x49U;
/// `fisub` and `pfisub`, by those bits: `0x4d`, `kFloatIntegerAdd` with `kFloatIntegerSubtractBit`.
constexpr std::uint32_t kFloatIntegerSubtract = 0x4DU;
/// The bit that makes `fiadd` `fisub`: `0x4`, which subtracts `fsrc2` from `fsrc1`.
constexpr std::uint32_t kFloatIntegerSubtractBit = 0x4U;
/// The source precision bit S and the result precision bit R: `0x180`, both set for `.dd` and both clear for `.ss`.
constexpr std::uint32_t kFloatPrecisionBits = 0x180U;
/// The P bit, which makes an instruction the pipelined form: `0x400`.
constexpr std::uint32_t kFloatPipelinedBit = 0x400U;
/// FSR.IRP, the graphics pipeline's result precision that a pipelined `fiadd` or `fisub` copies into `fsr`: bit `27`.
constexpr std::uint32_t kFsrIrpBit = 27;
/// The number of the last floating-point register, from which the register file counts down (`NdI860::m_frg`): `31`.
constexpr std::uint32_t kLastFloatRegister = 31;
/// The single-precision registers that always read `0` and take no write: `f0` and `f1`, so those below `2`.
constexpr std::uint32_t kFirstWrittenFloat = 2;
/// The double pair of `f0` and `f1`, which always reads `0` and takes no write: `0`.
constexpr std::uint32_t kZeroPair = 0;
/// `pfgt` and `pfle` by their extended opcode, `0x34`, which `pfeq` shares but for its lowest bit (`kFloatCompareMask`).
constexpr std::uint32_t kFloatCompare = 0x34U;
/// The bits of the extended opcode that name a compare (`kFloatCompare`): `0x7e`, all but the lowest.
constexpr std::uint32_t kFloatCompareMask = 0x7EU;
static_assert(static_cast<std::uint32_t>(DualMode::None) == 0 && static_cast<std::uint32_t>(DualMode::Temp) == 1 && static_cast<std::uint32_t>(DualMode::Full) == 2,
              "the code moves the dual-instruction mode on by adding and subtracting one");
static_assert(sizeof(bool) == 1, "the code reads and writes the dual-instruction flags as bytes of 0 and 1");

/**
 * @brief Whether an instruction is `pfgt`, `pfle` or `pfeq`, which in the dual-instruction mode keeps the condition
 *        code from before it for the core instruction of its pair (`insn_fcmp()`).
 * @param word The instruction.
 * @return `true` for a compare in either precision, with its D bit or without.
 */
bool IsFloatCompare(std::uint32_t word) {
  return ((word >> kOpcodeShift) & kOpcodeMask) == kOpFloating && (word & kFloatCompareMask) == kFloatCompare;
}

/** @brief What a cycle does for `NdI860::MarkDualInstruction()` before its low instruction. */
enum class DualMark : std::uint8_t {
  kNone,     ///< Nothing: the cycle begins at the high slot, its pair is plain, or the low instruction asks for nothing.
  kDualBit,  ///< The low instruction has its D bit, so an instruction asks for the mode.
  kDualNop,  ///< The low instruction is `d.fnop`, which asks for the mode only where it is on.
};

/**
 * @brief Whether the code writes a floating-point instruction out: `fiadd` or `fisub`, `.ss` or `.dd`, scalar or
 *        pipelined, where every register lies whole in the register file.
 *
 * A `.dd` takes even registers only, and a pipelined form an even destination, which the graphics pipeline may write in
 * either precision. Every other form, `.sd` and `.ds` among them, calls its handler.
 *
 * @param word The instruction, its primary opcode the floating-point escape.
 * @return `true` where the code writes it out.
 */
bool IsInlineFloatInteger(std::uint32_t word) {
  const std::uint32_t opcode = word & kFloatOpcodeMask;
  if (opcode != kFloatIntegerAdd && opcode != kFloatIntegerSubtract) {
    return false;
  }
  const std::uint32_t precision = word & kFloatPrecisionBits;
  if (precision != 0 && precision != kFloatPrecisionBits) {
    return false;
  }
  const bool wide = precision != 0;
  const bool pipelined = (word & kFloatPipelinedBit) != 0;
  constexpr std::uint32_t kOddRegister = 1;
  const auto even = [word](unsigned shift) { return ((word >> shift) & kOddRegister) == 0; };
  return (!wide || (even(kSource1Shift) && even(kSource2Shift))) && (!(wide || pipelined) || even(kDestinationShift));
}

/** @brief How an instruction is executed, by its primary opcode. @param word The instruction. @return Its treatment. */
Treatment TreatmentOf(std::uint32_t word) {
  switch ((word >> kOpcodeShift) & kOpcodeMask) {
    case kOpFloating:
      return IsInlineFloatInteger(word) ? Treatment::kFloatInteger : Treatment::kCall;
    case kOpAddUnsigned:
    case kOpAddUnsignedConst:
    case kOpSubtractUnsigned:
    case kOpSubtractUnsignedConst:
    case kOpSubtractSigned:
    case kOpSubtractSignedConst:
    case kOpShiftLeft:
    case kOpShiftLeftConst:
    case kOpAnd:
    case kOpAndConst:
    case kOpOr:
    case kOpOrConst:
    case kOpOrHigh:
      return Treatment::kInline;
    case kOpBranchNotEqual:
    case kOpBranchNotEqualConst:
    case kOpBranchEqual:
    case kOpBranchEqualConst:
    case kOpBranchCc:
    case kOpBranchNotCc:
      return Treatment::kBranch;
    case kOpUnknown06:
    case kOpStoreControl:
    case kOpBranchIndirect:
    case kOpTrap:
    case kOpCoreEscape:
    case kOpBranch:
    case kOpCall:
    case kOpBranchCcDelayed:
    case kOpBranchNotCcDelayed:
    case kOpBranchLoopAdd:
    case kOpUnknown32:
    case kOpUnknown36:
    case kOpUnknown3A:
    case kOpUnknown3E:
      return Treatment::kEnding;
    default:
      return Treatment::kCall;
  }
}

/** @brief A 16-bit constant sign-extended, as the decoder's `sign_ext(x, 16)` does. @param value The constant. @return It, as 32 bits. */
std::uint32_t SignExtend16(std::uint32_t value) {
  return (value & kImmediateSign) != 0 ? value | ~kImmediateMask : value;
}

/**
 * @brief Where a branch without a delay slot goes when it is taken, as `insn_bte()` and `insn_bc()` compute it.
 * @param pc The branch's address.
 * @param word The branch.
 * @return The target: four above the branch plus its offset in words, short for `bte` and `btne`, long for `bc` and `bnc`.
 */
std::uint32_t BranchTarget(std::uint32_t pc, std::uint32_t word) {  // NOLINT(bugprone-easily-swappable-parameters): the address, then the instruction, as the decoder orders them.
  const std::uint32_t opcode = (word >> kOpcodeShift) & kOpcodeMask;
  std::uint32_t offset = 0;
  if (opcode == kOpBranchCc || opcode == kOpBranchNotCc) {
    offset = word & kLongOffsetMask;
    if ((offset & kLongOffsetSign) != 0) {
      offset |= ~kLongOffsetMask;
    }
  } else {
    offset = SignExtend16(((word >> kShortOffsetHighShift) & kShortOffsetHigh) | (word & kShortOffsetLow));
  }
  return pc + kInstructionBytes + (offset * kInstructionBytes);
}

/** @brief Where the fields the code reaches lie, as offsets in bytes from `m_iregs`. */
struct Layout {
  std::uint32_t psr = 0;              ///< `m_cregs[CR_PSR]`.
  std::uint32_t epsr = 0;             ///< `m_cregs[CR_EPSR]`.
  std::uint32_t pc = 0;               ///< `m_pc`.
  std::uint32_t exiting_readmem = 0;  ///< `m_exiting_readmem`.
  std::uint32_t exiting_ifetch = 0;   ///< `m_exiting_ifetch`.
  std::uint32_t pc_updated = 0;       ///< `m_pc_updated`.
  std::uint32_t pending_trap = 0;     ///< `m_pending_trap`.
  std::uint32_t dim_cc_valid = 0;     ///< `m_DimCcValid`, a byte.
  std::uint32_t dim_cc = 0;           ///< `m_DimCc`, a byte.
  std::uint32_t dim = 0;              ///< `m_Dim`, a byte.
  std::uint32_t dim_op = 0;           ///< `m_DimOp`, a byte.
  std::uint32_t effects = 0;          ///< `m_Effects`, a double word.
  std::uint32_t batch_start = 0;      ///< `m_BatchStartEffects`, a double word.
  std::uint32_t batch_end = 0;        ///< `m_BatchEnd`, a double word.
  std::uint32_t round_end = 0;        ///< `m_RoundEnd`, a double word.
  std::uint32_t batch_cycles = 0;     ///< `m_BatchCycles`, a double word.
  std::uint32_t float_file = 0;       ///< `m_frg`, the floating-point register file, aligned as a double word.
  std::uint32_t fsr = 0;              ///< `m_cregs[CR_FSR]`.
  std::uint32_t graphics_value = 0;   ///< `m_G.val`, a double word.
  std::uint32_t graphics_double = 0;  ///< `m_G.stat.irp`, a byte.
  std::uintptr_t float_writes = 0;    ///< The address of `m_FloatWrites`, which lies beyond the reach of an offset.
  std::uintptr_t cache_addresses = 0;  ///< The address of `m_InstructionCacheAddress`, which lies beyond the reach of an offset.
};

/** @brief One instruction of a cycle. */
struct Slot {
  std::uint32_t pc = 0;          ///< Its address.
  std::uint32_t word = 0;        ///< The instruction.
  std::uintptr_t handler = 0;    ///< Its handler's address, from `m_DecodedPairs`; `0` by default.
};

/** @brief One cycle of a block: one plain or dual pair from the slot the cycle begins at. */
struct Cycle {
  std::uint32_t start = 0;        ///< The PC it begins at.
  std::uint32_t low = 0;          ///< The pair's instruction at its even address, for `m_PairHistory`.
  std::uint32_t high = 0;         ///< The pair's instruction four above it.
  std::size_t index = 0;          ///< The pair's instruction cache entry.
  std::array<Slot, 2> slots{};    ///< Its instructions, in order.
  std::size_t count = 0;          ///< How many of `slots` it executes: `1` or `2`.
  std::uint32_t next = 0;         ///< The PC the next cycle begins at where no branch is taken.
  DualMark mark = DualMark::kNone;  ///< What it does for `NdI860::MarkDualInstruction()` before its low instruction; `DualMark::kNone` by default.
};

/** @brief A stub that ends an instruction's cycle in `NdI860::TranslatedCycleEnds()`. */
struct EndStub {
  std::uint32_t pc = 0;     ///< The instruction's address.
  std::uint32_t start = 0;  ///< The address its cycle began at.
  A64Label label;           ///< The stub's label.
};

/** @brief The labels and stubs `BlockWriter` collects for one block, kept by the translator from one block to the next. */
struct WriterLists {
  std::vector<A64Label> cycle_labels;                      ///< Each cycle's label.
  std::vector<std::pair<std::uint32_t, A64Label>> exits;   ///< The stubs that leave with `m_pc` at a PC.
  std::vector<EndStub> ends;                               ///< The stubs that end an instruction's cycle in `NdI860::TranslatedCycleEnds()`.
  std::vector<std::pair<std::uint32_t, A64Label>> finishes;  ///< The stubs that leave the block with `m_pc` at a PC after ending the last cycle in `NdI860::TranslatedCycleEnds()`, as its fall-through path does.
  std::vector<std::pair<std::size_t, A64Label>> batch_ends;  ///< Each cycle's place and the label of its batch end stub (`BlockWriter::WriteBatchEnd()`).
  std::vector<std::pair<A64Label, A64Label>> switches;     ///< The stubs a taken branch to a pair's low slot reaches in a block that follows the dual-instruction mode, each with the label it goes on to after `BlockWriter::WriteDimSwitch()`.
};

/** @brief Writes one block's code for its cycles. */
class BlockWriter {
public:
  /**
   * @brief A writer for one block.
   * @param code Where the code goes.
   * @param lists The lists it collects labels and stubs in; it empties them before it writes.
   * @param layout Where the fields lie.
   * @param cycle_ends The address of `NdI860::TranslatedCycleEnds()`.
   * @param cycles The block's cycles, at least one.
   * @param ends_after Whether the last cycle ends the block through what one of its handlers may do (`Treatment::kEnding`).
   * @param dual Whether the code follows the dual-instruction mode (`I860Translator::Block::dual`).
   */
  BlockWriter(A64Emitter &code, WriterLists &lists, const Layout &layout, std::uintptr_t cycle_ends, const std::vector<Cycle> &cycles, bool ends_after, bool dual)
      : m_Code(&code), m_Lists(&lists), m_Layout(layout), m_CycleEnds(cycle_ends), m_Cycles(&cycles), m_EndsAfter(ends_after), m_Dual(dual) {}

  /** @brief Writes the padding, the code and its stubs, and binds every branch (`A64Emitter::Finish()`). */
  void Write() {
    m_Lists->cycle_labels.clear();
    m_Lists->exits.clear();
    m_Lists->ends.clear();
    m_Lists->finishes.clear();
    m_Lists->batch_ends.clear();
    m_Lists->switches.clear();
    for (std::size_t word = 0; word < kPaddingWords; ++word) {
      m_Code->Word(0);
    }
    m_Epilogue = m_Code->NewLabel();
    for (std::size_t cycle = 0; cycle < m_Cycles->size(); ++cycle) {
      m_Lists->cycle_labels.push_back(m_Code->NewLabel());
    }
    for (const Cycle &cycle : *m_Cycles) {
      for (std::size_t slot = 0; slot < cycle.count; ++slot) {
        const std::uint32_t word = cycle.slots.at(slot).word;
        const Treatment treatment = TreatmentOf(word);
        m_Calls = m_Calls || treatment == Treatment::kCall || treatment == Treatment::kEnding;
        m_Compares = m_Compares || (m_Dual && IsFloatCompare(word));
      }
    }
    Prologue();
    for (std::size_t cycle = 0; cycle < m_Cycles->size(); ++cycle) {
      WriteCycle(cycle);
    }
    Finish(m_Cycles->back().next);
    // The batch end stubs come before the exits, as each adds the exit it leaves through to `m_Exits`.
    for (const auto &[index, label] : m_Lists->batch_ends) {
      m_Code->Bind(label);
      WriteBatchEnd(index);
    }
    for (const auto &[stub, target] : m_Lists->switches) {
      m_Code->Bind(stub);
      WriteDimSwitch();
      m_Code->Branch(target);
    }
    for (const auto &[pc, label] : m_Lists->exits) {
      m_Code->Bind(label);
      StorePc(pc);
      m_Code->Branch(m_Epilogue);
    }
    for (const EndStub &end : m_Lists->ends) {
      m_Code->Bind(end.label);
      CallCycleEnds(end.pc, end.start);
      m_Code->Branch(m_Epilogue);
    }
    for (const auto &[pc, label] : m_Lists->finishes) {
      m_Code->Bind(label);
      Finish(pc);
    }
    m_Code->Bind(m_Epilogue);
    Epilogue();
    m_Code->Finish();
  }

private:
  /** @brief Opens the frame, saves `x19` to `x28`, loads them from the `Context` in `x0` and clears the flow flags as `StepPair()` does at a cycle's start. */
  void Prologue() {
    m_Code->OpenFrame(kFrameBytes);
    m_Code->AddImmediate64(kA64FramePointer, kA64StackPointer, 0);
    for (std::uint32_t pair = 0; pair < kRegisterPairs; ++pair) {
      m_Code->StorePairDoubles(kCore + (2 * pair), kCore + (2 * pair) + 1, kA64StackPointer, kSavedRegisters + (pair * kRegisterPairBytes));
    }
    for (std::uint32_t pair = 0; pair < kRegisterPairs; ++pair) {
      m_Code->LoadPairDoubles(kCore + (2 * pair), kCore + (2 * pair) + 1, kArgument0, pair * kRegisterPairBytes);
    }
    m_Code->StoreWord(kA64Zero, kFields, m_Layout.exiting_readmem);
    m_Code->StoreWord(kA64Zero, kFields, m_Layout.exiting_ifetch);
    m_Code->StoreWord(kA64Zero, kFields, m_Layout.pc_updated);
    m_Code->StoreWord(kA64Zero, kFields, m_Layout.pending_trap);
    m_Code->StoreWord(kA64Zero, kRaisedFaults, 0);
    m_Code->StoreByte(kA64Zero, kFields, m_Layout.dim_cc_valid);
  }

  /** @brief Stores the counters, restores `x19` to `x28`, closes the frame and returns. */
  void Epilogue() {
    Flush();
    for (std::uint32_t pair = 0; pair < kRegisterPairs; ++pair) {
      m_Code->LoadPairDoubles(kCore + (2 * pair), kCore + (2 * pair) + 1, kA64StackPointer, kSavedRegisters + (pair * kRegisterPairBytes));
    }
    m_Code->CloseFrame(kFrameBytes);
    m_Code->Return();
  }

  /** @brief Stores the running `m_PairsRecorded` and the `m_CyclesRun` that goes with it, for a handler or the caller to read. */
  void Flush() {
    m_Code->StoreDouble(kPairs, kPairsRecorded, 0);
    m_Code->AddRegister64(kFirst, kPairs, kCyclesOffset);
    m_Code->StoreDouble(kFirst, kCyclesRun, 0);
  }

  /** @brief Sets `m_pc`. @param pc The value. */
  void StorePc(std::uint32_t pc) {
    m_Code->MoveConstant32(kFirst, pc);
    m_Code->StoreWord(kFirst, kFields, m_Layout.pc);
  }

  /**
   * @brief Calls `NdI860::TranslatedCycleEnds()` for the instruction at `pc`.
   * @param pc The instruction whose trap it takes, if one is pending.
   * @param start The address its cycle began at, which such a trap saves for a high instruction in the dual-instruction mode.
   */
  void CallCycleEnds(std::uint32_t pc, std::uint32_t start) {  // NOLINT(bugprone-easily-swappable-parameters): the instruction, then its cycle, as `TranslatedCycleEnds()` takes them.
    m_Code->MoveRegister64(kArgument0, kCore);
    m_Code->MoveConstant32(kArgument1, pc);
    m_Code->MoveConstant32(kArgument2, start);
    m_Code->MoveConstant64(kCallee, m_CycleEnds);
    m_Code->CallRegister(kCallee);
  }

  /**
   * @brief Leaves the block after its last cycle with `m_pc` at `pc`, ending that cycle in
   *        `NdI860::TranslatedCycleEnds()` where a handler of it may have changed what the block assumes (`m_EndsAfter`).
   *        Without that, the last cycle has moved the dual-instruction mode on already where the block follows it.
   * @param pc The PC the next cycle begins at.
   */
  void Finish(std::uint32_t pc) {
    StorePc(pc);
    if (m_EndsAfter) {
      // No trap is pending here, so only `EndCycle()` acts, and the start is of no meaning.
      CallCycleEnds(pc, pc);
    }
    m_Code->Branch(m_Epilogue);
  }

  /** @brief The stub that leaves the block with `m_pc` at `pc`, one for each PC. @param pc The PC. @return Its label. */
  A64Label ExitTo(std::uint32_t pc) { return StubAt(m_Lists->exits, pc); }

  /** @brief The stub that leaves the block after its last cycle with `m_pc` at `pc` (`Finish()`). @param pc The PC. @return Its label. */
  A64Label FinishAt(std::uint32_t pc) { return StubAt(m_Lists->finishes, pc); }

  /**
   * @brief The stub that ends the cycle of the instruction at `pc` in `NdI860::TranslatedCycleEnds()`, one for each
   *        instruction, as each lies in one cycle of the block.
   * @param pc The instruction.
   * @param start The address its cycle began at.
   * @return Its label.
   */
  A64Label EndAt(std::uint32_t pc, std::uint32_t start) {  // NOLINT(bugprone-easily-swappable-parameters): the instruction, then its cycle, as `CallCycleEnds()` takes them.
    for (const EndStub &end : m_Lists->ends) {
      if (end.pc == pc) {
        return end.label;
      }
    }
    const A64Label label = m_Code->NewLabel();
    m_Lists->ends.push_back(EndStub{.pc = pc, .start = start, .label = label});
    return label;
  }

  /**
   * @brief The stub for a PC among `stubs`, made where there is none yet.
   * @param stubs The stubs of one kind.
   * @param pc The PC.
   * @return Its label.
   */
  A64Label StubAt(std::vector<std::pair<std::uint32_t, A64Label>> &stubs, std::uint32_t pc) {
    for (const auto &[stub_pc, label] : stubs) {
      if (stub_pc == pc) {
        return label;
      }
    }
    const A64Label label = m_Code->NewLabel();
    stubs.emplace_back(pc, label);
    return label;
  }

  /**
   * @brief Writes one cycle: the end of the batch, a dropped translation, the pair's history entry, its instructions,
   *        and in a block that follows the dual-instruction mode what `StepPair<true>()` does for the mode.
   * @param index The cycle's place in the block.
   */
  void WriteCycle(std::size_t index) {
    const Cycle &cycle = m_Cycles->at(index);
    m_Code->Bind(m_Lists->cycle_labels.at(index));
    m_Code->Compare64(kPairs, kLimit);
    const A64Label batch_end = m_Code->NewLabel();
    m_Lists->batch_ends.emplace_back(index, batch_end);
    m_Code->BranchIf(A64Condition::kHigherOrSame, batch_end);
    if (m_Calls) {
      m_Code->LoadByte(kFirst, kDropped, 0);
      m_Code->BranchIfNotZero32(kFirst, ExitTo(cycle.start));
    }
    // The block's first entry holds its pair as the block begins, and keeps it, as nothing within the block changes the
    // cache but the cycle that ends it. Any other entry may have been emptied since the translation.
    if (cycle.index != m_Cycles->front().index) {
      WriteEntryHeld(cycle);
    }
    // RecordPair(): the entry at `m_PairsRecorded` modulo the ring's size, three words each.
    m_Code->KeepLowBits32(kFirst, kPairs, kHistoryIndexBits);
    m_Code->AddShifted32(kFirst, kFirst, kFirst, 1);
    m_Code->AddExtendedWord64(kFirst, kHistory, kFirst, 2);
    m_Code->MoveConstant32(kSecond, cycle.start);
    m_Code->MoveConstant32(kResult, cycle.low);
    m_Code->MoveConstant32(kControl, cycle.high);
    m_Code->StorePairWords(kSecond, kResult, kFirst, 0);
    m_Code->StoreWord(kControl, kFirst, 2 * sizeof(std::uint32_t));
    m_Code->AddImmediate64(kPairs, kPairs, 1);
    if (m_Compares) {
      m_Code->StoreByte(kA64Zero, kFields, m_Layout.dim_cc_valid);
    }
    WriteDualMark(cycle.mark);
    const bool last = index + 1 == m_Cycles->size();
    for (std::size_t slot = 0; slot < cycle.count; ++slot) {
      const Slot &instruction = cycle.slots.at(slot);
      // In the dual-instruction mode a compare keeps the condition code from before it for the instruction after it.
      const bool after_compare = m_Dual && slot == 1 && IsFloatCompare(cycle.slots.at(0).word);
      switch (TreatmentOf(instruction.word)) {
        case Treatment::kInline:
          WriteArithmetic(instruction.word, after_compare);
          break;
        case Treatment::kBranch:
          WriteBranch(instruction, m_EndsAfter && last, after_compare);
          break;
        case Treatment::kFloatInteger:
          WriteFloatInteger(instruction);
          break;
        case Treatment::kCall:
        case Treatment::kEnding:
          WriteCall(instruction, cycle.start);
          break;
      }
    }
    // The last cycle of a block that ends after it moves the mode on in `NdI860::TranslatedCycleEnds()`.
    if (m_Dual && (cycle.next & kInstructionBytes) == 0 && !(m_EndsAfter && last)) {
      WriteDimSwitch();
    }
  }

  /**
   * @brief Writes the look at a cycle's instruction cache entry: where the entry holds no pair at the cycle's address,
   *        as after ITI, the block leaves with `m_pc` at the cycle's start, and the interpreter fetches the pair. Where
   *        it holds one there, it is the pair the block was translated from, as a refill with another drops the block
   *        (`I860Translator::Refilled()`).
   * @param cycle The cycle.
   */
  void WriteEntryHeld(const Cycle &cycle) {
    m_Code->MoveConstant64(kSecond, m_Layout.cache_addresses + (cycle.index * sizeof(std::uint32_t)));
    m_Code->LoadWord(kFirst, kSecond, 0);
    m_Code->MoveConstant32(kSecond, cycle.start & ~kPairAlignment);
    m_Code->ExclusiveOrShifted32(kFirst, kFirst, kSecond, 0);
    m_Code->BranchIfNotZero32(kFirst, ExitTo(cycle.start));
  }

  /**
   * @brief Writes what `NdI860::MarkDualInstruction()` does for a cycle's low instruction.
   * @param mark What the cycle does for it.
   */
  void WriteDualMark(DualMark mark) {
    switch (mark) {
      case DualMark::kNone:
        break;
      case DualMark::kDualBit:
        m_Code->MoveConstant32(kFirst, 1);
        m_Code->StoreByte(kFirst, kFields, m_Layout.dim_op);
        break;
      case DualMark::kDualNop:
        m_Code->LoadByte(kFirst, kFields, m_Layout.dim);
        m_Code->CompareImmediate32(kFirst, 0);
        m_Code->SetIf32(kFirst, A64Condition::kNotEqual);
        m_Code->StoreByte(kFirst, kFields, m_Layout.dim_op);
        break;
    }
  }

  /**
   * @brief Writes what `NdI860::DimSwitch()` does at a pair boundary: nothing where the mode is off and nothing asked
   *        for it, and otherwise the mode moved on by whether an instruction asked, one step up to `DualMode::Full` or
   *        one step down to `DualMode::None`, and the request cleared.
   */
  void WriteDimSwitch() {
    const A64Label done = m_Code->NewLabel();
    const A64Label asked = m_Code->NewLabel();
    const A64Label store = m_Code->NewLabel();
    m_Code->LoadByte(kFirst, kFields, m_Layout.dim);
    m_Code->LoadByte(kSecond, kFields, m_Layout.dim_op);
    m_Code->Or32(kResult, kFirst, kSecond);
    m_Code->BranchIfZero64(kResult, done);
    m_Code->CompareImmediate32(kFirst, 0);
    m_Code->SetIf32(kResult, A64Condition::kNotEqual);
    m_Code->BranchIfNotZero32(kSecond, asked);
    // Nothing asked: `Full` becomes `Temp` and `Temp` becomes `None`.
    m_Code->Subtract32(kResult, kFirst, kResult);
    m_Code->Branch(store);
    // Asked, with `w10` at `1`: `None` becomes `Temp`, and `Temp` and `Full` become `Full`.
    m_Code->Bind(asked);
    m_Code->AddShifted32(kResult, kResult, kSecond, 0);
    m_Code->Bind(store);
    m_Code->StoreByte(kResult, kFields, m_Layout.dim);
    m_Code->StoreByte(kA64Zero, kFields, m_Layout.dim_op);
    m_Code->Bind(done);
  }

  /**
   * @brief Writes the stub a cycle reaches where the batch has no cycle left: as `NdI860::RunBatches()` does, it moves
   *        the batch on where the batch had an effect and the round has a batch left, and goes on at the cycle;
   *        otherwise it leaves the block with `m_pc` at the cycle's start.
   * @param index The cycle's place in the block.
   */
  void WriteBatchEnd(std::size_t index) {
    const A64Label leave = ExitTo(m_Cycles->at(index).start);
    m_Code->LoadDouble(kFirst, kFields, m_Layout.effects);
    m_Code->LoadDouble(kSecond, kFields, m_Layout.batch_start);
    m_Code->Compare64(kFirst, kSecond);
    m_Code->BranchIf(A64Condition::kEqual, leave);
    m_Code->LoadDouble(kSecond, kFields, m_Layout.round_end);
    m_Code->Compare64(kLimit, kSecond);
    m_Code->BranchIf(A64Condition::kHigherOrSame, leave);
    m_Code->StoreDouble(kFirst, kFields, m_Layout.batch_start);
    m_Code->LoadDouble(kSecond, kFields, m_Layout.batch_cycles);
    m_Code->AddRegister64(kLimit, kLimit, kSecond);
    m_Code->StoreDouble(kLimit, kFields, m_Layout.batch_end);
    m_Code->Branch(m_Lists->cycle_labels.at(index));
  }

  /** @brief The offset of an integer register from `m_iregs`. @param word The instruction. @param shift Where its number lies. @return The offset. */
  static std::uint32_t RegisterOffset(std::uint32_t word, unsigned shift) {
    return ((word >> shift) & kRegisterMask) * static_cast<std::uint32_t>(sizeof(std::uint32_t));
  }

  /** @brief Writes bit `0` of a register into a bit of a control register. @param offset The control register's offset. @param source The register. @param bit The bit. */
  void WriteControlBit(std::uint32_t offset, A64Register source, std::uint32_t bit) {  // NOLINT(bugprone-easily-swappable-parameters): the place, the value, then the bit, as `bfi` orders them.
    m_Code->LoadWord(kControl, kFields, offset);
    m_Code->InsertBit32(kControl, source, bit);
    m_Code->StoreWord(kControl, kFields, offset);
  }

  /**
   * @brief Writes the new PSR.CC in `w13` into the PSR, as `NdI860::SetConditionCode()` does.
   * @param after_compare Whether a compare in the dual-instruction mode may have run before in the pair, so that PSR.CC
   *        is written only where `m_DimCcValid` is clear. The look uses `w9`.
   */
  void WriteConditionCode(bool after_compare) {
    if (!after_compare) {
      WriteControlBit(m_Layout.psr, kCcBit, kPsrCcBit);
      return;
    }
    const A64Label kept = m_Code->NewLabel();
    m_Code->LoadByte(kFirst, kFields, m_Layout.dim_cc_valid);
    m_Code->BranchIfNotZero32(kFirst, kept);
    WriteControlBit(m_Layout.psr, kCcBit, kPsrCcBit);
    m_Code->Bind(kept);
  }

  /**
   * @brief Writes an integer instruction out, as its handler executes it: the sources, the result, PSR.CC and EPSR.OF
   *        where it sets them, and the destination unless it is `r0`.
   * @param word The instruction, one `TreatmentOf()` calls `Treatment::kInline`.
   * @param after_compare Whether a compare in the dual-instruction mode may have run before it in its pair, so that
   *        PSR.CC is left as the compare set it where `m_DimCcValid` is set (`NdI860::SetConditionCode()`).
   */
  void WriteArithmetic(std::uint32_t word, bool after_compare) {
    const std::uint32_t opcode = (word >> kOpcodeShift) & kOpcodeMask;
    const std::uint32_t immediate = word & kImmediateMask;
    m_Code->LoadWord(kSecond, kFields, RegisterOffset(word, kSource2Shift));
    switch (opcode) {
      case kOpAddUnsignedConst:
      case kOpSubtractUnsignedConst:
      case kOpSubtractSignedConst:
        m_Code->MoveConstant32(kFirst, SignExtend16(immediate));
        break;
      case kOpShiftLeftConst:
        m_Code->MoveConstant32(kFirst, SignExtend16(immediate) & kShiftCountMask);
        break;
      case kOpAndConst:
      case kOpOrConst:
        m_Code->MoveConstant32(kFirst, immediate);
        break;
      case kOpOrHigh:
        m_Code->MoveConstant32(kFirst, immediate << kHighHalfShift);
        break;
      default:
        m_Code->LoadWord(kFirst, kFields, RegisterOffset(word, kSource1Shift));
        break;
    }
    switch (opcode) {
      case kOpAddUnsigned:
      case kOpAddUnsignedConst:
        // CC and OF are both the carry out of bit 31.
        m_Code->AddSetFlags32(kResult, kFirst, kSecond);
        m_Code->SetIf32(kCcBit, A64Condition::kHigherOrSame);
        WriteConditionCode(after_compare);
        WriteControlBit(m_Layout.epsr, kCcBit, kEpsrOfBit);
        break;
      case kOpSubtractUnsigned:
      case kOpSubtractUnsignedConst:
        // CC is set where `src2 <= src1` unsigned, which is the carry of `src1 - src2`, and OF is its inverse.
        m_Code->SubtractSetFlags32(kResult, kFirst, kSecond);
        m_Code->SetIf32(kCcBit, A64Condition::kHigherOrSame);
        m_Code->SetIf32(kOfBit, A64Condition::kLower);
        WriteConditionCode(after_compare);
        WriteControlBit(m_Layout.epsr, kOfBit, kEpsrOfBit);
        break;
      case kOpSubtractSigned:
      case kOpSubtractSignedConst:
        // CC is set where `src2 > src1` signed, and OF is the signed overflow of `src1 - src2`.
        m_Code->SubtractSetFlags32(kResult, kFirst, kSecond);
        m_Code->SetIf32(kCcBit, A64Condition::kLess);
        m_Code->SetIf32(kOfBit, A64Condition::kOverflow);
        WriteConditionCode(after_compare);
        WriteControlBit(m_Layout.epsr, kOfBit, kEpsrOfBit);
        break;
      case kOpShiftLeft:
      case kOpShiftLeftConst:
        // `lslv` takes the count modulo 32, as `shl` masks it.
        m_Code->ShiftLeftVariable32(kResult, kSecond, kFirst);
        break;
      case kOpAnd:
      case kOpAndConst:
        m_Code->AndSetFlags32(kResult, kFirst, kSecond);
        m_Code->SetIf32(kCcBit, A64Condition::kEqual);
        WriteConditionCode(after_compare);
        break;
      default:
        m_Code->Or32(kResult, kFirst, kSecond);
        m_Code->CompareImmediate32(kResult, 0);
        m_Code->SetIf32(kCcBit, A64Condition::kEqual);
        WriteConditionCode(after_compare);
        break;
    }
    const std::uint32_t destination = RegisterOffset(word, kDestinationShift);
    if (destination != 0) {
      m_Code->StoreWord(kResult, kFields, destination);
    }
  }

  /**
   * @brief Writes a branch without a delay slot out. Taken, it goes on at the block's cycle that begins at the target,
   *        or leaves the block for it; not taken, it falls through to the next cycle, which begins four above it.
   * @param slot The branch, one `TreatmentOf()` calls `Treatment::kBranch`.
   * @param finishes Whether its cycle is the last of a block that ends after it (`m_EndsAfter`). Taken, such a branch
   *        leaves the block as the fall-through path does (`Finish()`), as the other instruction of its cycle may have
   *        set PSR.KNF or PSR.IM, which `NdI860::RunToBatchEnd()` looks at before a block. Otherwise, in a block that
   *        follows the dual-instruction mode, a taken branch to a pair's low slot moves the mode on first
   *        (`WriteDimSwitch()`), as the cycle ends at a pair boundary.
   * @param after_compare Whether a compare in the dual-instruction mode may have run before it in its pair, so that
   *        `bc` and `bnc` decide by the condition code the compare kept (`m_DimCc`) where `m_DimCcValid` is set.
   */
  void WriteBranch(const Slot &slot, bool finishes, bool after_compare) {
    const std::uint32_t opcode = (slot.word >> kOpcodeShift) & kOpcodeMask;
    const std::uint32_t target = BranchTarget(slot.pc, slot.word);
    A64Label taken = finishes ? FinishAt(target) : ExitTo(target);
    for (std::size_t index = 0; index < m_Cycles->size() && !finishes; ++index) {
      if (m_Cycles->at(index).start == target) {
        taken = m_Lists->cycle_labels.at(index);
        break;
      }
    }
    if (m_Dual && !finishes && (target & kInstructionBytes) == 0) {
      const A64Label stub = m_Code->NewLabel();
      m_Lists->switches.emplace_back(stub, taken);
      taken = stub;
    }
    switch (opcode) {
      case kOpBranchCc:
      case kOpBranchNotCc: {
        const A64Label decided = m_Code->NewLabel();
        const A64Label kept = m_Code->NewLabel();
        if (after_compare) {
          m_Code->LoadByte(kFirst, kFields, m_Layout.dim_cc_valid);
          m_Code->BranchIfNotZero32(kFirst, kept);
        }
        m_Code->LoadWord(kControl, kFields, m_Layout.psr);
        m_Code->TestBit32(kControl, kPsrCcBit);
        m_Code->BranchIf(opcode == kOpBranchCc ? A64Condition::kNotEqual : A64Condition::kEqual, taken);
        if (after_compare) {
          m_Code->Branch(decided);
          m_Code->Bind(kept);
          m_Code->LoadByte(kFirst, kFields, m_Layout.dim_cc);
          if (opcode == kOpBranchCc) {
            m_Code->BranchIfNotZero32(kFirst, taken);
          } else {
            m_Code->BranchIfZero64(kFirst, taken);
          }
        }
        m_Code->Bind(decided);
        break;
      }
      default: {
        m_Code->LoadWord(kSecond, kFields, RegisterOffset(slot.word, kSource2Shift));
        if (opcode == kOpBranchNotEqualConst || opcode == kOpBranchEqualConst) {
          m_Code->MoveConstant32(kFirst, (slot.word >> kSource1Shift) & kRegisterMask);
        } else {
          m_Code->LoadWord(kFirst, kFields, RegisterOffset(slot.word, kSource1Shift));
        }
        m_Code->SubtractSetFlags32(kA64Zero, kFirst, kSecond);
        const bool on_equal = opcode == kOpBranchEqual || opcode == kOpBranchEqualConst;
        m_Code->BranchIf(on_equal ? A64Condition::kEqual : A64Condition::kNotEqual, taken);
        break;
      }
    }
  }

  /** @brief The offset of a single-precision register from `m_iregs`, as `get_fregval_s()` finds it. @param number The register, `0` to `31`. @return The offset. */
  [[nodiscard]] std::uint32_t SingleOffset(std::uint32_t number) const {
    return m_Layout.float_file + ((kLastFloatRegister - number) * static_cast<std::uint32_t>(sizeof(std::uint32_t)));
  }

  /** @brief The offset of a double-precision pair from `m_iregs`, as `get_fregval_d()` finds it. @param number The pair's even number, `0` to `30`. @return The offset, a multiple of eight. */
  [[nodiscard]] std::uint32_t DoubleOffset(std::uint32_t number) const { return SingleOffset(number + 1); }

  /**
   * @brief Loads a floating-point register's bits into a host register, in the host's byte order.
   * @param target The host register: its `w` view for a single, its `x` view for a double.
   * @param number The register, or the double pair's even number.
   * @param wide Whether it is a double pair.
   */
  void LoadFloatBits(A64Register target, std::uint32_t number, bool wide) {
    if (wide) {
      m_Code->LoadDouble(target, kFields, DoubleOffset(number));
      m_Code->ReverseBytes64(target, target);
    } else {
      m_Code->LoadWord(target, kFields, SingleOffset(number));
      m_Code->ReverseBytes32(target, target);
    }
  }

  /**
   * @brief Writes bits into a floating-point register as `set_fregval_s()` or `set_fregval_d()` does: zeros into `f0`
   *        and `f1`, and otherwise the bits, most significant byte first, with the writer noted (`NoteFloatWrite()`).
   * @param number The register, or the double pair's even number.
   * @param wide Whether it is a double pair.
   * @param source The host register with the bits, its `w` or `x` view; it keeps them.
   * @param pc The instruction's address, the writer a snapshot names.
   */
  void StoreFloatBits(std::uint32_t number, bool wide, A64Register source, std::uint32_t pc) {  // NOLINT(bugprone-easily-swappable-parameters): the register, its width, the bits, then the writer, as `set_fregval_*()` and `NoteFloatWrite()` take them.
    if (wide ? number == kZeroPair : number < kFirstWrittenFloat) {
      if (wide) {
        m_Code->StoreDouble(kA64Zero, kFields, DoubleOffset(number));
      } else {
        m_Code->StoreWord(kA64Zero, kFields, SingleOffset(number));
      }
      return;
    }
    if (wide) {
      m_Code->ReverseBytes64(kFirst, source);
      m_Code->StoreDouble(kFirst, kFields, DoubleOffset(number));
    } else {
      m_Code->ReverseBytes32(kFirst, source);
      m_Code->StoreWord(kFirst, kFields, SingleOffset(number));
    }
    // NoteFloatWrite(): the instruction's address and the cycle count `Flush()` would store, for each register.
    m_Code->MoveConstant64(kCallee, m_Layout.float_writes + (number * sizeof(I860FloatWrite)));
    m_Code->MoveConstant32(kFirst, pc);
    m_Code->AddRegister64(kSecond, kPairs, kCyclesOffset);
    const std::uint32_t count = wide ? 2 : 1;
    for (std::uint32_t entry = 0; entry < count; ++entry) {
      const auto at = static_cast<std::uint32_t>(entry * sizeof(I860FloatWrite));
      m_Code->StoreWord(kFirst, kCallee, at + static_cast<std::uint32_t>(offsetof(I860FloatWrite, address)));
      m_Code->StoreDouble(kSecond, kCallee, at + static_cast<std::uint32_t>(offsetof(I860FloatWrite, cycle)));
    }
  }

  /**
   * @brief Writes `fiadd` or `fisub` out, as `insn_fiadd_sub()` executes it: an effect counted as `decode_escape()`
   *        counts it, the sum or difference of the registers' bits as integers, and for the scalar form the result into
   *        `fdest`. The pipelined form copies its precision into FSR.IRP, writes `fdest` from the graphics pipeline in
   *        the precision the stage holds, and puts its result into the stage.
   * @param slot The instruction, one `IsInlineFloatInteger()` accepts.
   */
  void WriteFloatInteger(const Slot &slot) {
    const std::uint32_t word = slot.word;
    const bool wide = (word & kFloatPrecisionBits) != 0;
    const bool pipelined = (word & kFloatPipelinedBit) != 0;
    const std::uint32_t destination = (word >> kDestinationShift) & kRegisterMask;
    m_Code->LoadDouble(kFirst, kFields, m_Layout.effects);
    m_Code->AddImmediate64(kFirst, kFirst, 1);
    m_Code->StoreDouble(kFirst, kFields, m_Layout.effects);
    LoadFloatBits(kFirst, (word >> kSource1Shift) & kRegisterMask, wide);
    LoadFloatBits(kSecond, (word >> kSource2Shift) & kRegisterMask, wide);
    const bool subtract = (word & kFloatIntegerSubtractBit) != 0;
    if (wide) {
      if (subtract) {
        m_Code->SubtractRegister64(kResult, kFirst, kSecond);
      } else {
        m_Code->AddRegister64(kResult, kFirst, kSecond);
      }
    } else if (subtract) {
      m_Code->Subtract32(kResult, kFirst, kSecond);
    } else {
      m_Code->AddShifted32(kResult, kFirst, kSecond, 0);
    }
    if (!pipelined) {
      StoreFloatBits(destination, wide, kResult, slot.pc);
      return;
    }
    m_Code->MoveConstant32(kCcBit, wide ? 1U : 0U);
    WriteControlBit(m_Layout.fsr, kCcBit, kFsrIrpBit);
    const A64Label handed_double = m_Code->NewLabel();
    const A64Label handed_on = m_Code->NewLabel();
    m_Code->LoadByte(kControl, kFields, m_Layout.graphics_double);
    m_Code->BranchIfNotZero32(kControl, handed_double);
    m_Code->LoadWord(kHandedOn, kFields, m_Layout.graphics_value);
    StoreFloatBits(destination, false, kHandedOn, slot.pc);
    m_Code->Branch(handed_on);
    m_Code->Bind(handed_double);
    m_Code->LoadDouble(kHandedOn, kFields, m_Layout.graphics_value);
    StoreFloatBits(destination, true, kHandedOn, slot.pc);
    m_Code->Bind(handed_on);
    // A single result leaves the stage's other four bytes as they are, as `m_G.val.s` does.
    if (wide) {
      m_Code->StoreDouble(kResult, kFields, m_Layout.graphics_value);
    } else {
      m_Code->StoreWord(kResult, kFields, m_Layout.graphics_value);
    }
    m_Code->MoveConstant32(kControl, wide ? 1U : 0U);
    m_Code->StoreByte(kControl, kFields, m_Layout.graphics_double);
  }

  /**
   * @brief Writes a call of an instruction's handler, as `StepPair<true>()` makes it: the counters and `m_pc` stored
   *        first, the cycle ended in `NdI860::TranslatedCycleEnds()` where the handler set a trap or the PC, and the
   *        flow flags cleared otherwise.
   * @param slot The instruction.
   * @param start The address its cycle began at (`NdI860::TranslatedCycleEnds()`).
   */
  void WriteCall(const Slot &slot, std::uint32_t start) {
    Flush();
    StorePc(slot.pc);
    m_Code->MoveRegister64(kArgument0, kCore);
    m_Code->MoveConstant32(kArgument1, slot.word);
    m_Code->MoveConstant64(kCallee, slot.handler);
    m_Code->CallRegister(kCallee);
    m_Code->LoadWord(kFirst, kFields, m_Layout.pending_trap);
    m_Code->LoadWord(kSecond, kFields, m_Layout.pc_updated);
    m_Code->Or32(kFirst, kFirst, kSecond);
    m_Code->BranchIfNotZero32(kFirst, EndAt(slot.pc, start));
    m_Code->StoreWord(kA64Zero, kFields, m_Layout.exiting_readmem);
    m_Code->StoreWord(kA64Zero, kFields, m_Layout.exiting_ifetch);
    m_Code->StoreWord(kA64Zero, kRaisedFaults, 0);
  }

  A64Emitter *m_Code = nullptr;                              ///< Where the code goes; the constructor sets it, never `nullptr` after.
  WriterLists *m_Lists = nullptr;                            ///< The labels and stubs of the block being written; the constructor sets it, never `nullptr` after.
  Layout m_Layout;                                           ///< Where the fields lie.
  std::uintptr_t m_CycleEnds = 0;                            ///< The address of `NdI860::TranslatedCycleEnds()`; the constructor sets it.
  const std::vector<Cycle> *m_Cycles = nullptr;              ///< The block's cycles; the constructor sets it, never `nullptr` after.
  bool m_EndsAfter = false;                                  ///< Whether the last cycle ends the block through a handler; the constructor sets it.
  bool m_Dual = false;                                       ///< Whether the code follows the dual-instruction mode (`I860Translator::Block::dual`); the constructor sets it.
  bool m_Compares = false;                                   ///< Whether the code follows the mode and a cycle holds a compare, so each cycle clears `m_DimCcValid` as it begins; `false` until `Write()` finds one.
  bool m_Calls = false;                                     ///< Whether any cycle calls a handler, and so must look whether the blocks were dropped; `false` until `Write()` finds one.
  A64Label m_Epilogue;                                       ///< The epilogue's label.
};

static_assert(sizeof(std::uintptr_t) == sizeof(std::uint64_t), "the code holds addresses in x registers");

}  // namespace

/** @brief The emitter, the cycles and the writer's lists of a translation, which keep their storage for the next. */
struct I860Translator::Workspace {
  A64Emitter code{nullptr, 0};  ///< The emitter; `Translate()` starts it again on the code memory (`A64Emitter::Restart()`).
  std::vector<Cycle> cycles;    ///< The block's cycles; `Translate()` empties it first.
  WriterLists lists;            ///< The writer's labels and stubs; `BlockWriter::Write()` empties them first.
};

I860Translator::I860Translator() : m_Workspace(std::make_unique<Workspace>()) {}

I860Translator::~I860Translator() = default;

bool I860Translator::Run(NdI860 &core) {
  if (!Available()) {
    return false;
  }
  const std::size_t key = KeyOf(core.m_pc);
  std::size_t place = Find(core.m_pc);
  // A block cut short before a pair the cache did not hold is translated again, at once, once the cache holds it, so the
  // block runs on along its path. A block translated after ITI or beside code that shares its entries keeps one cycle
  // otherwise.
  if (place != kNoPlace) {
    const std::uint32_t cut = m_Blocks.at(place).cut;
    if (cut != NdI860::kNoInstructionPair && core.m_InstructionCacheAddress.at(NdI860::InstructionCacheIndex(cut)) == cut) {
      DropBlock(place);
      place = kNoPlace;
      m_Heat.at(key) = kTranslateAfterCycles - 1;
    }
  }
  if (place == kNoPlace) {
    std::uint8_t &heat = m_Heat.at(key);
    if (heat == kNeverTranslated) {
      return false;
    }
    ++heat;
    if (heat < kTranslateAfterCycles) {
      return false;
    }
    place = Translate(core, key);
    if (place == kNoPlace) {
      m_Heat.at(key) = kNeverTranslated;
      return false;
    }
  }
  // A block of plain pairs alone leaves the mode as it is, so it runs only while the mode is off and nothing asks for it.
  if (!m_Blocks.at(place).dual && (core.m_Dim != DualMode::None || core.m_DimOp)) {
    return false;
  }
  const std::size_t before = core.m_PairsRecorded;
  const Context context{
      .core = &core,
      .fields = &core.m_iregs[0],
      .history = core.m_PairHistory.data(),
      .cycles_offset = core.m_CyclesRun.load(std::memory_order_relaxed) - before,
      .raised_faults = &core.m_RaisedFaults,
      .limit = core.m_BatchEnd,
      .pairs = before,
      .dropped = &m_Dropped,
      .pairs_recorded = &core.m_PairsRecorded,
      .cycles_run = &core.m_CyclesRun,
  };
  // Every block there is now is valid as it begins.
  m_Dropped = 0;
  // The code memory holds the block's code, which takes the context's address as its one argument.
  const auto block = reinterpret_cast<void (*)(const Context *)>(m_Blocks.at(place).code);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
  block(&context);
  return core.m_PairsRecorded != before;
}

void I860Translator::Drop() {
  m_Blocks.fill(Block{});
  m_BlockPcs.fill(NdI860::kNoInstructionPair);
  m_Heat.fill(0);
  m_NextWay.fill(0);
  m_Covers.fill(0);
  m_Used = 0;
  m_Dropped = 1;
}

void I860Translator::DropStale(std::uint32_t vaddr, std::uint64_t pair) {
  const std::size_t index = NdI860::InstructionCacheIndex(vaddr);
  // A block covers a run of at most `kMostBlockCycles` entries from its first, so only a block that begins at one of
  // the entries up to that many below `index` can cover it, `below` entries into its run.
  for (std::size_t below = 0; below < kMostBlockCycles && m_Covers.at(index) != 0; ++below) {
    const std::size_t first = (index + kCacheEntries - below) % kCacheEntries;
    for (std::size_t place = first * kSlotsPerEntry * kWays; place < (first + 1) * kSlotsPerEntry * kWays; ++place) {
      const Block &block = m_Blocks.at(place);
      if (block.entries > below && block.address + static_cast<std::uint32_t>(below * kPairBytes) == vaddr && m_BlockPairs.at(place).at(below) != pair) {
        DropBlock(place);
      }
    }
  }
}

void I860Translator::Refilled(std::uint32_t vaddr, std::uint64_t pair) {
  const std::size_t index = NdI860::InstructionCacheIndex(vaddr);
  // An entry no block covers has no block to drop, and the block translated next notes its own pairs (`Note()`).
  if (m_Covers.at(index) == 0) {
    return;
  }
  const std::size_t note = NoteOf(vaddr);
  if (note != kCheckedAddresses && m_CheckedPairs.at(index).at(note) == pair) {
    return;
  }
  DropStale(vaddr, pair);
  // Every block left that covers the entry from this address holds this pair there.
  Note(vaddr, pair);
}

std::size_t I860Translator::NoteOf(std::uint32_t vaddr) const {
  const std::array<std::uint32_t, kCheckedAddresses> &addresses = m_CheckedAddresses.at(NdI860::InstructionCacheIndex(vaddr));
  std::size_t note = kCheckedAddresses;
  for (std::size_t candidate = 0; candidate < kCheckedAddresses; ++candidate) {
    if (addresses.at(candidate) == vaddr) {
      note = candidate;
    }
  }
  return note;
}

void I860Translator::Note(std::uint32_t vaddr, std::uint64_t pair) {  // NOLINT(bugprone-easily-swappable-parameters): the address, then its pair, as `Refilled()` takes them.
  const std::size_t index = NdI860::InstructionCacheIndex(vaddr);
  std::size_t note = NoteOf(vaddr);
  if (note == kCheckedAddresses) {
    note = m_NextChecked.at(index);
    m_NextChecked.at(index) = static_cast<std::uint8_t>((note + 1) % kCheckedAddresses);
    m_CheckedAddresses.at(index).at(note) = vaddr;
  }
  m_CheckedPairs.at(index).at(note) = pair;
}

void I860Translator::DropBlock(std::size_t place) {
  Block &block = m_Blocks.at(place);
  const std::size_t key = place / kWays;
  const std::size_t first = key / kSlotsPerEntry;
  for (std::size_t entry = 0; entry < block.entries; ++entry) {
    --m_Covers.at((first + entry) % kCacheEntries);
  }
  if (block.entries != 0) {
    m_Dropped = 1;
  }
  block = Block{};
  m_BlockPcs.at(place) = NdI860::kNoInstructionPair;
  m_Heat.at(key) = 0;
}

std::size_t I860Translator::KeyOf(std::uint32_t pc) { return (NdI860::InstructionCacheIndex(pc & ~kPairAlignment) * kSlotsPerEntry) + ((pc / kInstructionBytes) & 1U); }

std::size_t I860Translator::Find(std::uint32_t pc) const {
  const std::size_t key = KeyOf(pc);
  for (std::size_t place = key * kWays; place < (key + 1) * kWays; ++place) {
    if (m_BlockPcs.at(place) == pc) {
      return place;
    }
  }
  return kNoPlace;
}

std::size_t I860Translator::Translate(NdI860 &core, std::size_t key) {
  // Where the fields lie from `m_iregs`, each within the reach of the instruction that loads or stores it.
  const auto base = reinterpret_cast<std::uintptr_t>(&core.m_iregs[0]);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the code reaches fields at their offsets.
  bool reachable = true;
  const auto offset = [base, &reachable](const void *field, std::uintptr_t largest) {
    const std::uintptr_t bytes = reinterpret_cast<std::uintptr_t>(field) - base;  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
    reachable = reachable && bytes <= largest;
    return static_cast<std::uint32_t>(bytes);
  };
  // A `ldr x` or `str x` also needs its offset in whole double words.
  const auto double_offset = [&offset, &reachable](const void *field) {
    const std::uint32_t bytes = offset(field, kLargestDoubleOffset);
    reachable = reachable && bytes % sizeof(std::uint64_t) == 0;
    return bytes;
  };
  static_assert(sizeof(core.m_BatchEnd) == sizeof(std::uint64_t) && sizeof(core.m_Effects) == sizeof(std::uint64_t), "the code reaches the batch fields as double words");
  const Layout layout{
      .psr = offset(&core.m_cregs[NdI860::CR_PSR], kLargestWordOffset),
      .epsr = offset(&core.m_cregs[NdI860::CR_EPSR], kLargestWordOffset),
      .pc = offset(&core.m_pc, kLargestWordOffset),
      .exiting_readmem = offset(&core.m_exiting_readmem, kLargestWordOffset),
      .exiting_ifetch = offset(&core.m_exiting_ifetch, kLargestWordOffset),
      .pc_updated = offset(&core.m_pc_updated, kLargestWordOffset),
      .pending_trap = offset(&core.m_pending_trap, kLargestWordOffset),
      .dim_cc_valid = offset(&core.m_DimCcValid, kLargestByteOffset),
      .dim_cc = offset(&core.m_DimCc, kLargestByteOffset),
      .dim = offset(&core.m_Dim, kLargestByteOffset),
      .dim_op = offset(&core.m_DimOp, kLargestByteOffset),
      .effects = double_offset(&core.m_Effects),
      .batch_start = double_offset(&core.m_BatchStartEffects),
      .batch_end = double_offset(&core.m_BatchEnd),
      .round_end = double_offset(&core.m_RoundEnd),
      .batch_cycles = double_offset(&core.m_BatchCycles),
      .float_file = double_offset(&core.m_frg[0]),
      .fsr = offset(&core.m_cregs[NdI860::CR_FSR], kLargestWordOffset),
      .graphics_value = double_offset(&core.m_G.val),
      .graphics_double = offset(&core.m_G.stat.irp, kLargestByteOffset),
      .float_writes = reinterpret_cast<std::uintptr_t>(core.m_FloatWrites.data()),  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the code writes the entries at their address.
      .cache_addresses = reinterpret_cast<std::uintptr_t>(core.m_InstructionCacheAddress.data()),  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the code reads the entries at their address.
  };
  // The last single-precision register's word lies in reach as well.
  reachable = reachable && layout.float_file + (kLastFloatRegister * sizeof(std::uint32_t)) <= kLargestWordOffset;
  if (!reachable) {
    return kNoPlace;
  }

  // The cycles along the fall-through path, each a plain or dual pair the cache holds. A block translated while the
  // dual-instruction mode is on or asked for follows it, as does one that holds a dual pair.
  std::vector<Cycle> &cycles = m_Workspace->cycles;
  cycles.clear();
  bool ends_after = false;
  bool dual = core.m_Dim != DualMode::None || core.m_DimOp;
  std::uint32_t pc = core.m_pc;
  std::uint32_t cut = NdI860::kNoInstructionPair;
  while (cycles.size() < kMostBlockCycles && !ends_after) {
    const std::uint32_t vaddr = pc & ~kPairAlignment;
    const std::size_t index = NdI860::InstructionCacheIndex(vaddr);
    const NdI860::DecodedPair &decoded = core.m_DecodedPairs.at(index);
    if (core.m_InstructionCacheAddress.at(index) != vaddr) {
      cut = vaddr;
      break;
    }
    if (decoded.kind == NdI860::PairKind::kGeneral) {
      break;
    }
    const std::uint64_t pair = core.m_InstructionCache.at(index);
    Cycle cycle{.start = pc, .low = static_cast<std::uint32_t>(pair), .high = static_cast<std::uint32_t>(pair >> kWordBits), .index = index, .next = vaddr + kPairBytes};
    if (decoded.kind == NdI860::PairKind::kDual) {
      dual = true;
      // `StepPair<true>()` marks the low instruction of a dual pair where the cycle begins there.
      if ((pc & kInstructionBytes) == 0 && cycle.low == NdI860::kDualNop) {
        cycle.mark = DualMark::kDualNop;
      } else if ((pc & kInstructionBytes) == 0 && NdI860::HasDualBit(cycle.low)) {
        cycle.mark = DualMark::kDualBit;
      }
    }
    const std::array<Slot, 2> pair_slots{
        Slot{.pc = vaddr, .word = cycle.low, .handler = reinterpret_cast<std::uintptr_t>(decoded.low)},  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the code calls the handler at its address.
        Slot{.pc = vaddr + kInstructionBytes, .word = cycle.high, .handler = reinterpret_cast<std::uintptr_t>(decoded.high)},  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast)
    };
    for (std::size_t slot = (pc & kInstructionBytes) != 0 ? 1 : 0; slot < pair_slots.size(); ++slot) {
      const Slot &instruction = pair_slots.at(slot);
      cycle.slots.at(cycle.count) = instruction;
      ++cycle.count;
      const Treatment treatment = TreatmentOf(instruction.word);
      ends_after = ends_after || treatment == Treatment::kEnding;
      if (treatment == Treatment::kBranch) {
        // A branch ends its cycle: not taken, the next begins at the instruction after it.
        cycle.next = instruction.pc + kInstructionBytes;
        break;
      }
    }
    cycles.push_back(cycle);
    pc = cycle.next;
  }
  if (cycles.empty()) {
    return kNoPlace;
  }

  const auto cycle_ends = reinterpret_cast<std::uintptr_t>(&NdI860::TranslatedCycleEnds);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the code calls it at its address.
  // The cycles step from one entry to the next or stay in one, so the block covers the run from its first to its last,
  // each entry holding the pair at the address one pair above the entry before.
  const auto entries = static_cast<std::uint8_t>(((cycles.back().index + kCacheEntries - cycles.front().index) % kCacheEntries) + 1);
  A64Emitter &code = m_Workspace->code;
  m_Memory.BeginWriting();
  for (int attempt = 0; attempt < 2; ++attempt) {
    std::uint32_t *first = m_Memory.Words() + m_Used;  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic): `m_Used` is within the capacity.
    code.Restart(first, m_Memory.Capacity() - m_Used);
    BlockWriter(code, m_Workspace->lists, layout, cycle_ends, cycles, ends_after, dual).Write();
    if (!code.Overflowed()) {
      m_Memory.Written(first, code.Size());
      // An empty way of the entry takes the block, and otherwise the way whose turn it is gives its block up first.
      std::size_t place = key * kWays;
      while (place < ((key + 1) * kWays) - 1 && m_Blocks.at(place).entries != 0) {
        ++place;
      }
      if (m_Blocks.at(place).entries != 0) {
        place = (key * kWays) + m_NextWay.at(key);
        m_NextWay.at(key) = static_cast<std::uint8_t>((m_NextWay.at(key) + 1) % kWays);
        DropBlock(place);
      }
      m_BlockPcs.at(place) = cycles.front().start;
      m_Blocks.at(place) = Block{.address = cycles.front().start & ~kPairAlignment, .code = first + kPaddingWords, .entries = entries, .dual = dual, .cut = cut};  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic): the padding is part of the block.
      m_Used += code.Size();
      for (std::size_t entry = 0; entry < entries; ++entry) {
        const std::size_t index = (cycles.front().index + entry) % kCacheEntries;
        ++m_Covers.at(index);
        m_BlockPairs.at(place).at(entry) = core.m_InstructionCache.at(index);
        Note(core.m_InstructionCacheAddress.at(index), core.m_InstructionCache.at(index));
      }
      ++m_Translated;
      return place;
    }
    if (m_Used == 0) {
      break;
    }
    // A full code memory starts again empty, with no block.
    Drop();
  }
  m_Memory.Written(m_Memory.Words(), 0);
  return kNoPlace;
}

}  // namespace prvsly::dimension
