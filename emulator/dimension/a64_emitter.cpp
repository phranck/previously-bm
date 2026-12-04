/**
 * @file a64_emitter.cpp
 * @brief The encodings of the AArch64 instructions `A64Emitter` appends, from the Arm Architecture Reference Manual's
 *        instruction classes, each named by the instruction it opens.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/dimension/a64_emitter.hpp"

namespace prvsly::dimension {

namespace {

/// `ldr wt, [xn, #imm]` with the offset `0`; the offset, divided by `4`, goes into bits 10 to 21.
constexpr std::uint32_t kLoadWord = 0xB9400000U;
/// `str wt, [xn, #imm]` with the offset `0`, scaled as `kLoadWord`.
constexpr std::uint32_t kStoreWord = 0xB9000000U;
/// `ldrb wt, [xn, #imm]` with the offset `0`, unscaled.
constexpr std::uint32_t kLoadByte = 0x39400000U;
/// `strb wt, [xn, #imm]` with the offset `0`, unscaled.
constexpr std::uint32_t kStoreByte = 0x39000000U;
/// `ldr wt, [xn, wm, uxtw]`, an unscaled register offset zero-extended from a word.
constexpr std::uint32_t kLoadWordIndexed = 0xB8604800U;
/// `ldr xt, [xn, #imm]` with the offset `0`; the offset, divided by `8`, goes into bits 10 to 21.
constexpr std::uint32_t kLoadDouble = 0xF9400000U;
/// `str xt, [xn, #imm]` with the offset `0`, scaled as `kLoadDouble`.
constexpr std::uint32_t kStoreDouble = 0xF9000000U;
/// `stp wt1, wt2, [xn, #imm]` with the offset `0`; the offset, divided by `4`, goes into bits 15 to 21.
constexpr std::uint32_t kStorePairWords = 0x29000000U;
/// `ldp xt1, xt2, [xn, #imm]` with the offset `0`; the offset, divided by `8`, goes into bits 15 to 21.
constexpr std::uint32_t kLoadPairDoubles = 0xA9400000U;
/// `stp xt1, xt2, [xn, #imm]` with the offset `0`, scaled as `kLoadPairDoubles`.
constexpr std::uint32_t kStorePairDoubles = 0xA9000000U;
/// `stp xt1, xt2, [xn, #imm]!`, which writes the address back first.
constexpr std::uint32_t kStorePairDoublesPreIndex = 0xA9800000U;
/// `ldp xt1, xt2, [xn], #imm`, which writes the address back after.
constexpr std::uint32_t kLoadPairDoublesPostIndex = 0xA8C00000U;
/// `movz wd, #imm16, lsl #(16 * hw)`; the half word goes into bits 5 to 20, `hw` into 21 and 22.
constexpr std::uint32_t kMoveWide32 = 0x52800000U;
/// `movk wd, #imm16, lsl #(16 * hw)`, laid out as `kMoveWide32`.
constexpr std::uint32_t kMoveKeep32 = 0x72800000U;
/// `movz xd, #imm16, lsl #(16 * hw)`, laid out as `kMoveWide32`.
constexpr std::uint32_t kMoveWide64 = 0xD2800000U;
/// `movk xd, #imm16, lsl #(16 * hw)`, laid out as `kMoveWide32`.
constexpr std::uint32_t kMoveKeep64 = 0xF2800000U;
/// `orr xd, xzr, xm`, which is `mov xd, xm`.
constexpr std::uint32_t kMoveRegister64 = 0xAA0003E0U;
/// `add xd, xn, #imm12`; the immediate goes into bits 10 to 21.
constexpr std::uint32_t kAddImmediate64 = 0x91000000U;
/// `add xd, xn, xm, lsl #shift`; the shift goes into bits 10 to 15.
constexpr std::uint32_t kAddShifted64 = 0x8B000000U;
/// `sub xd, xn, xm`.
constexpr std::uint32_t kSubtractRegister64 = 0xCB000000U;
/// `add xd, xn, wm, uxtw #shift`; the shift goes into bits 10 to 12.
constexpr std::uint32_t kAddExtendedWord64 = 0x8B204000U;
/// `add wd, wn, wm, lsl #shift`; the shift goes into bits 10 to 15.
constexpr std::uint32_t kAddShifted32 = 0x0B000000U;
/// `adds wd, wn, wm`.
constexpr std::uint32_t kAddSetFlags32 = 0x2B000000U;
/// `subs wd, wn, wm`.
constexpr std::uint32_t kSubtractSetFlags32 = 0x6B000000U;
/// `subs wzr, wn, #imm12`, which is `cmp wn, #imm12`.
constexpr std::uint32_t kCompareImmediate32 = 0x7100001FU;
/// `subs xzr, xn, xm`, which is `cmp xn, xm`.
constexpr std::uint32_t kCompare64 = 0xEB00001FU;
/// `ands wd, wn, wm`.
constexpr std::uint32_t kAndSetFlags32 = 0x6A000000U;
/// `orr wd, wn, wm`.
constexpr std::uint32_t kOr32 = 0x2A000000U;
/// `eor wd, wn, wm, lsl #shift`; the shift goes into bits 10 to 15.
constexpr std::uint32_t kExclusiveOrShifted32 = 0x4A000000U;
/// `ubfm wd, wn, #immr, #imms`, of which `ubfx` is the form with `immr = lsb` and `imms = lsb + width - 1`.
constexpr std::uint32_t kUnsignedBitFieldMove32 = 0x53000000U;
/// `rev wd, wn`.
constexpr std::uint32_t kReverseBytes32 = 0x5AC00800U;
/// `rev xd, xn`.
constexpr std::uint32_t kReverseBytes64 = 0xDAC00C00U;
/// `sub wd, wn, wm`.
constexpr std::uint32_t kSubtract32 = 0x4B000000U;
/// `lslv wd, wn, wm`.
constexpr std::uint32_t kShiftLeftVariable32 = 0x1AC02000U;
/// `and wd, wn, #bitmask` with `N`, `immr` and `imms` all `0`; `immr` goes into bits 16 to 21 and `imms` into 10 to 15.
constexpr std::uint32_t kAndImmediate32 = 0x12000000U;
/// `ands wzr, wn, #bitmask`, which is `tst wn, #bitmask`, laid out as `kAndImmediate32`.
constexpr std::uint32_t kTestImmediate32 = 0x7200001FU;
/// `bfm wd, wn, #immr, #imms`, of which `bfi` is the form with `immr = -lsb mod 32` and `imms = width - 1`.
constexpr std::uint32_t kBitFieldMove32 = 0x33000000U;
/// `csinc wd, wzr, wzr, cond`, which is `cset wd, invert(cond)`; the condition goes into bits 12 to 15.
constexpr std::uint32_t kSetIf32 = 0x1A9F07E0U;
/// `b label`; the offset in words goes into bits 0 to 25.
constexpr std::uint32_t kBranch = 0x14000000U;
/// `b.cond label`; the offset in words goes into bits 5 to 23 and the condition into 0 to 3.
constexpr std::uint32_t kBranchIf = 0x54000000U;
/// `cbnz wt, label`; the offset in words goes into bits 5 to 23.
constexpr std::uint32_t kBranchIfNotZero32 = 0x35000000U;
/// `cbz xt, label`, laid out as `kBranchIfNotZero32`.
constexpr std::uint32_t kBranchIfZero64 = 0xB4000000U;
/// `blr xn`.
constexpr std::uint32_t kCallRegister = 0xD63F0000U;
/// `ret`, which returns through `x30`.
constexpr std::uint32_t kReturn = 0xD65F03C0U;

/// The bit at which an instruction's first source register `Rn` begins: `5`.
constexpr unsigned kRnShift = 5;
/// The bit at which a second register `Rt2` of a load or store pair begins: `10`.
constexpr unsigned kRt2Shift = 10;
/// The bit at which a register operand `Rm` begins: `16`.
constexpr unsigned kRmShift = 16;
/// The bit at which a 12-bit immediate or a scaled offset begins: `10`.
constexpr unsigned kImm12Shift = 10;
/// The bit at which a load or store pair's 7-bit offset begins: `15`.
constexpr unsigned kImm7Shift = 15;
/// The mask of a 7-bit offset: `0x7f`.
constexpr std::uint32_t kImm7Mask = 0x7FU;
/// The bit at which a shift amount or `imms` begins: `10`.
constexpr unsigned kImm6Shift = 10;
/// The bit at which `immr` begins: `16`.
constexpr unsigned kImmrShift = 16;
/// The bit at which a move's half-word index `hw` begins: `21`.
constexpr unsigned kHalfWordShift = 21;
/// The bit at which a move's 16-bit immediate begins: `5`.
constexpr unsigned kImm16Shift = 5;
/// The bits in a half word: `16`.
constexpr unsigned kHalfWordBits = 16;
/// The mask of a half word: `0xffff`.
constexpr std::uint64_t kHalfWordMask = 0xFFFFU;
/// How many half words an `x` register holds: `4`.
constexpr unsigned kHalfWords64 = 4;
/// The bit at which a `csinc`'s condition begins: `12`.
constexpr unsigned kConditionShift = 12;
/// The bit at which a conditional branch's 19-bit offset begins: `5`.
constexpr unsigned kImm19Shift = 5;
/// The mask of a 19-bit offset: `0x7ffff`.
constexpr std::uint32_t kImm19Mask = 0x7FFFFU;
/// The mask of a 26-bit offset: `0x3ffffff`.
constexpr std::uint32_t kImm26Mask = 0x3FFFFFFU;
/// The bits a branch word keeps of its opcode, to tell a `b` (`kBranch`) from the forms with a 19-bit offset: `0xfc000000`.
constexpr std::uint32_t kBranchOpcodeMask = 0xFC000000U;
/// The bits in a `w` register: `32`.
constexpr std::uint32_t kWordBits = 32;
/// The bytes in a `w` register: `4`.
constexpr std::uint32_t kWordBytes = 4;
/// The bytes in an `x` register: `8`.
constexpr std::uint32_t kDoubleBytes = 8;
/// The bit that inverts a condition code: `1`.
constexpr std::uint32_t kInvertCondition = 1;

/**
 * @brief Lays out the registers of an instruction with a destination and up to two sources.
 * @param target `Rd` or `Rt`, bits 0 to 4.
 * @param first `Rn`, bits 5 to 9.
 * @param second `Rm`, bits 16 to 20.
 * @return The bits, to be ORed into the opcode.
 */
constexpr std::uint32_t Registers(A64Register target, A64Register first, A64Register second) {
  return target | (first << kRnShift) | (second << kRmShift);
}

}  // namespace

void A64Emitter::Restart(std::uint32_t *words, std::size_t capacity) {
  m_pWords = words;
  m_Capacity = capacity;
  m_Size = 0;
  m_Overflowed = false;
  m_Labels.clear();
  m_Fixups.clear();
}

A64Label A64Emitter::NewLabel() {
  m_Labels.push_back(kUnbound);
  return A64Label{.id = m_Labels.size() - 1};
}

void A64Emitter::Bind(A64Label label) { m_Labels.at(label.id) = m_Size; }

void A64Emitter::Finish() {
  for (const Fixup &fixup : m_Fixups) {
    const std::size_t target = m_Labels.at(fixup.label.id);
    if (target == kUnbound || fixup.at >= m_Capacity) {
      m_Overflowed = true;
      continue;
    }
    // The offset counts words from the branch, so a backward one is negative and keeps its low bits.
    const auto offset = static_cast<std::uint32_t>(target - fixup.at);
    std::uint32_t &word = m_pWords[fixup.at];  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic): the index is below the capacity.
    if ((word & kBranchOpcodeMask) == kBranch) {
      word |= offset & kImm26Mask;
    } else {
      word |= (offset & kImm19Mask) << kImm19Shift;
    }
  }
  m_Fixups.clear();
}

void A64Emitter::Word(std::uint32_t word) {
  if (m_Size < m_Capacity) {
    m_pWords[m_Size] = word;  // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic): the index is below the capacity.
  } else {
    m_Overflowed = true;
  }
  ++m_Size;
}

void A64Emitter::LoadWord(A64Register target, A64Register base, std::uint32_t offset) {
  Word(kLoadWord | ((offset / kWordBytes) << kImm12Shift) | Registers(target, base, 0));
}

void A64Emitter::StoreWord(A64Register source, A64Register base, std::uint32_t offset) {
  Word(kStoreWord | ((offset / kWordBytes) << kImm12Shift) | Registers(source, base, 0));
}

void A64Emitter::StoreByte(A64Register source, A64Register base, std::uint32_t offset) {
  Word(kStoreByte | (offset << kImm12Shift) | Registers(source, base, 0));
}

void A64Emitter::LoadByte(A64Register target, A64Register base, std::uint32_t offset) {
  Word(kLoadByte | (offset << kImm12Shift) | Registers(target, base, 0));
}

void A64Emitter::LoadWordIndexed(A64Register target, A64Register base, A64Register index) {
  Word(kLoadWordIndexed | Registers(target, base, index));
}

void A64Emitter::LoadDouble(A64Register target, A64Register base, std::uint32_t offset) {
  Word(kLoadDouble | ((offset / kDoubleBytes) << kImm12Shift) | Registers(target, base, 0));
}

void A64Emitter::StoreDouble(A64Register source, A64Register base, std::uint32_t offset) {
  Word(kStoreDouble | ((offset / kDoubleBytes) << kImm12Shift) | Registers(source, base, 0));
}

void A64Emitter::StorePairWords(A64Register first, A64Register second, A64Register base, std::uint32_t offset) {
  Word(kStorePairWords | (((offset / kWordBytes) & kImm7Mask) << kImm7Shift) | (second << kRt2Shift) | Registers(first, base, 0));
}

void A64Emitter::LoadPairDoubles(A64Register first, A64Register second, A64Register base, std::uint32_t offset) {
  Word(kLoadPairDoubles | (((offset / kDoubleBytes) & kImm7Mask) << kImm7Shift) | (second << kRt2Shift) | Registers(first, base, 0));
}

void A64Emitter::StorePairDoubles(A64Register first, A64Register second, A64Register base, std::uint32_t offset) {
  Word(kStorePairDoubles | (((offset / kDoubleBytes) & kImm7Mask) << kImm7Shift) | (second << kRt2Shift) | Registers(first, base, 0));
}

void A64Emitter::OpenFrame(std::uint32_t bytes) {
  // The offset is negative: its seven bits are the two's complement of the size in double words.
  const std::uint32_t offset = (0U - (bytes / kDoubleBytes)) & kImm7Mask;
  Word(kStorePairDoublesPreIndex | (offset << kImm7Shift) | (kA64LinkRegister << kRt2Shift) |
       Registers(kA64FramePointer, kA64StackPointer, 0));
}

void A64Emitter::CloseFrame(std::uint32_t bytes) {
  Word(kLoadPairDoublesPostIndex | (((bytes / kDoubleBytes) & kImm7Mask) << kImm7Shift) | (kA64LinkRegister << kRt2Shift) |
       Registers(kA64FramePointer, kA64StackPointer, 0));
}

void A64Emitter::MoveConstant32(A64Register target, std::uint32_t value) {
  Word(kMoveWide32 | ((value & static_cast<std::uint32_t>(kHalfWordMask)) << kImm16Shift) | target);
  const std::uint32_t high = value >> kHalfWordBits;
  if (high != 0) {
    Word(kMoveKeep32 | (1U << kHalfWordShift) | (high << kImm16Shift) | target);
  }
}

void A64Emitter::MoveConstant64(A64Register target, std::uint64_t value) {
  Word(kMoveWide64 | static_cast<std::uint32_t>((value & kHalfWordMask) << kImm16Shift) | target);
  for (unsigned half = 1; half < kHalfWords64; ++half) {
    const auto bits = static_cast<std::uint32_t>((value >> (half * kHalfWordBits)) & kHalfWordMask);
    if (bits != 0) {
      Word(kMoveKeep64 | (half << kHalfWordShift) | (bits << kImm16Shift) | target);
    }
  }
}

void A64Emitter::MoveRegister64(A64Register target, A64Register source) { Word(kMoveRegister64 | (source << kRmShift) | target); }

void A64Emitter::AddImmediate64(A64Register target, A64Register source, std::uint32_t value) {
  Word(kAddImmediate64 | (value << kImm12Shift) | Registers(target, source, 0));
}

void A64Emitter::AddRegister64(A64Register target, A64Register first, A64Register second) {
  AddShifted64(target, first, second, 0);
}

void A64Emitter::AddShifted64(A64Register target, A64Register first, A64Register second, std::uint32_t shift) {
  Word(kAddShifted64 | (shift << kImm6Shift) | Registers(target, first, second));
}

void A64Emitter::SubtractRegister64(A64Register target, A64Register first, A64Register second) {
  Word(kSubtractRegister64 | Registers(target, first, second));
}

void A64Emitter::AddExtendedWord64(A64Register target, A64Register base, A64Register index, std::uint32_t shift) {
  Word(kAddExtendedWord64 | (shift << kImm12Shift) | Registers(target, base, index));
}

void A64Emitter::AddShifted32(A64Register target, A64Register first, A64Register second, std::uint32_t shift) {
  Word(kAddShifted32 | (shift << kImm6Shift) | Registers(target, first, second));
}

void A64Emitter::AddSetFlags32(A64Register target, A64Register first, A64Register second) {
  Word(kAddSetFlags32 | Registers(target, first, second));
}

void A64Emitter::SubtractSetFlags32(A64Register target, A64Register first, A64Register second) {
  Word(kSubtractSetFlags32 | Registers(target, first, second));
}

void A64Emitter::CompareImmediate32(A64Register first, std::uint32_t value) {
  Word(kCompareImmediate32 | (value << kImm12Shift) | (first << kRnShift));
}

void A64Emitter::Compare64(A64Register first, A64Register second) { Word(kCompare64 | (first << kRnShift) | (second << kRmShift)); }

void A64Emitter::AndSetFlags32(A64Register target, A64Register first, A64Register second) {
  Word(kAndSetFlags32 | Registers(target, first, second));
}

void A64Emitter::Or32(A64Register target, A64Register first, A64Register second) { Word(kOr32 | Registers(target, first, second)); }

void A64Emitter::ExclusiveOrShifted32(A64Register target, A64Register first, A64Register second, std::uint32_t shift) {
  Word(kExclusiveOrShifted32 | (shift << kImm6Shift) | Registers(target, first, second));
}

void A64Emitter::ExtractBits32(A64Register target, A64Register source, std::uint32_t lsb, std::uint32_t width) {
  Word(kUnsignedBitFieldMove32 | (lsb << kImmrShift) | ((lsb + width - 1) << kImm6Shift) | Registers(target, source, 0));
}

void A64Emitter::ReverseBytes32(A64Register target, A64Register source) { Word(kReverseBytes32 | Registers(target, source, 0)); }

void A64Emitter::ReverseBytes64(A64Register target, A64Register source) { Word(kReverseBytes64 | Registers(target, source, 0)); }

void A64Emitter::Subtract32(A64Register target, A64Register first, A64Register second) {
  Word(kSubtract32 | Registers(target, first, second));
}

void A64Emitter::ShiftLeftVariable32(A64Register target, A64Register value, A64Register amount) {
  Word(kShiftLeftVariable32 | Registers(target, value, amount));
}

void A64Emitter::KeepLowBits32(A64Register target, A64Register source, std::uint32_t bits) {
  // A run of `bits` ones from bit 0: no rotation, and `imms` one below the run's length.
  Word(kAndImmediate32 | ((bits - 1) << kImm6Shift) | Registers(target, source, 0));
}

void A64Emitter::TestBit32(A64Register source, std::uint32_t bit) {  // NOLINT(bugprone-easily-swappable-parameters): the register, then the bit, as `tst` orders them.
  TestBits32(source, bit, 1);
}

void A64Emitter::TestBits32(A64Register source, std::uint32_t first, std::uint32_t count) {
  // A run of `count` ones from bit 0, rotated right by `immr` so that it starts at bit `first`.
  const std::uint32_t rotation = (kWordBits - first) % kWordBits;
  Word(kTestImmediate32 | (rotation << kImmrShift) | ((count - 1) << kImm6Shift) | (source << kRnShift));
}

void A64Emitter::InsertBit32(A64Register target, A64Register source, std::uint32_t bit) {  // NOLINT(bugprone-easily-swappable-parameters): the target, the source, then the bit, as `bfi` orders them.
  const std::uint32_t rotation = (kWordBits - bit) % kWordBits;
  Word(kBitFieldMove32 | (rotation << kImmrShift) | Registers(target, source, 0));
}

void A64Emitter::SetIf32(A64Register target, A64Condition condition) {
  Word(kSetIf32 | ((static_cast<std::uint32_t>(condition) ^ kInvertCondition) << kConditionShift) | target);
}

void A64Emitter::BranchTo(std::uint32_t word, A64Label label) {
  m_Fixups.push_back(Fixup{.at = m_Size, .label = label});
  Word(word);
}

void A64Emitter::Branch(A64Label label) { BranchTo(kBranch, label); }

void A64Emitter::BranchIf(A64Condition condition, A64Label label) { BranchTo(kBranchIf | static_cast<std::uint32_t>(condition), label); }

void A64Emitter::BranchIfNotZero32(A64Register source, A64Label label) { BranchTo(kBranchIfNotZero32 | source, label); }

void A64Emitter::BranchIfZero64(A64Register source, A64Label label) { BranchTo(kBranchIfZero64 | source, label); }

void A64Emitter::CallRegister(A64Register target) { Word(kCallRegister | (target << kRnShift)); }

void A64Emitter::Return() { Word(kReturn); }

}  // namespace prvsly::dimension
