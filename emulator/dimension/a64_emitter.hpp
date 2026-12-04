/**
 * @file a64_emitter.hpp
 * @brief Writes AArch64 instructions into a buffer of words: the few the i860's translator
 *        (`i860_translator.hpp`) emits, with labels that branches may name before they are bound.
 *
 * Each method appends one instruction, or a short fixed sequence where its comment says so. The emitter only writes
 * words; whether they may run is the business of `CodeMemory` (`code_memory.hpp`). It writes nothing past the
 * capacity it was given and says so (`Overflowed()`), so a caller checks once at the end.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_EMULATOR_DIMENSION_A64_EMITTER_HPP_
#define PRVSLY_EMULATOR_DIMENSION_A64_EMITTER_HPP_

#include <cstddef>
#include <cstdint>
#include <vector>

namespace prvsly::dimension {

/// An AArch64 general register's number, `0` to `30`, or `kA64Zero` for the zero register or the stack pointer, as the
/// instruction reads that number. A method writes the 32-bit view (`w`) or the 64-bit view (`x`) as its name says.
using A64Register = std::uint32_t;

/// The number that names the zero register (`wzr`, `xzr`), or the stack pointer where an instruction reads it as a base:
/// `31`.
inline constexpr A64Register kA64Zero = 31;
/// The stack pointer's number in a load, a store or an `add` with an immediate: `31`, the same as `kA64Zero`.
inline constexpr A64Register kA64StackPointer = 31;
/// The link register `x30`, which `blr` writes.
inline constexpr A64Register kA64LinkRegister = 30;
/// The frame pointer `x29`.
inline constexpr A64Register kA64FramePointer = 29;

/// The condition of a conditional branch or a `cset`, by its AArch64 code.
enum class A64Condition : std::uint32_t {
  kEqual = 0,             ///< `eq`: the Z flag is set.
  kNotEqual = 1,          ///< `ne`: the Z flag is clear.
  kHigherOrSame = 2,      ///< `hs`: the C flag is set, an unsigned `>=` after a compare, a carry after an add.
  kLower = 3,             ///< `lo`: the C flag is clear.
  kOverflow = 6,          ///< `vs`: the V flag is set, a signed overflow.
  kNoOverflow = 7,        ///< `vc`: the V flag is clear.
  kGreaterOrEqual = 10,   ///< `ge`: a signed `>=` after a compare.
  kLess = 11,             ///< `lt`: a signed `<` after a compare.
};

/** @brief A label: a place in the code that branches name, bound once to a word's index (`A64Emitter::Bind()`). */
struct A64Label {
  std::size_t id = 0;  ///< Its number among the emitter's labels, from `0` up in the order `NewLabel()` gave them; `0` by default, the first.
};

/** @brief Appends AArch64 instructions to a buffer of words and binds the branches to their labels. */
class A64Emitter {
public:
  /**
   * @brief An emitter that writes at the start of `words`.
   * @param words The buffer; it outlives the emitter, and nothing else writes it meanwhile.
   * @param capacity How many words it holds; the emitter writes no further and notes the overflow instead.
   */
  A64Emitter(std::uint32_t *words, std::size_t capacity) : m_pWords(words), m_Capacity(capacity) {}

  /**
   * @brief Starts again at the start of another buffer, with no word, no label and no branch, as a new emitter would.
   *
   * The lists of labels and branches keep the storage they have grown, so an emitter used for one block after another
   * allocates only while a block needs more labels than any before it.
   *
   * @param words The buffer; it outlives this use of the emitter, and nothing else writes it meanwhile.
   * @param capacity How many words it holds.
   */
  void Restart(std::uint32_t *words, std::size_t capacity);

  /** @brief How many words have been appended. @return The count, also past the capacity, where nothing was written. */
  [[nodiscard]] std::size_t Size() const { return m_Size; }
  /** @brief Whether an instruction did not fit or a label stayed unbound at `Finish()`. @return `true` then, and the code is not to run. */
  [[nodiscard]] bool Overflowed() const { return m_Overflowed; }

  /** @brief A new label, not bound yet. @return It. */
  [[nodiscard]] A64Label NewLabel();
  /** @brief Binds a label to the next word appended. @param label The label, bound at most once. */
  void Bind(A64Label label);
  /** @brief Points every branch at its label. A label still unbound marks the code overflowed (`Overflowed()`). */
  void Finish();

  /** @brief Appends a raw word, such as padding. @param word The word. */
  void Word(std::uint32_t word);

  /** @brief `ldr wt, [xn, #offset]`. @param target The register loaded. @param base The base. @param offset A multiple of `4` below `16384`. */
  void LoadWord(A64Register target, A64Register base, std::uint32_t offset);
  /** @brief `str wt, [xn, #offset]`. @param source The register stored. @param base The base. @param offset A multiple of `4` below `16384`. */
  void StoreWord(A64Register source, A64Register base, std::uint32_t offset);
  /** @brief `strb wt, [xn, #offset]`. @param source The register stored. @param base The base. @param offset Below `4096`. */
  void StoreByte(A64Register source, A64Register base, std::uint32_t offset);
  /** @brief `ldrb wt, [xn, #offset]`. @param target The register loaded. @param base The base. @param offset Below `4096`. */
  void LoadByte(A64Register target, A64Register base, std::uint32_t offset);
  /** @brief `ldr wt, [xn, wm, uxtw]`, a word from a base plus a zero-extended byte offset. @param target The register loaded. @param base The base. @param index The offset in bytes, unscaled. */
  void LoadWordIndexed(A64Register target, A64Register base, A64Register index);
  /** @brief `ldr xt, [xn, #offset]`. @param target The register loaded. @param base The base. @param offset A multiple of `8` below `32768`. */
  void LoadDouble(A64Register target, A64Register base, std::uint32_t offset);
  /** @brief `str xt, [xn, #offset]`. @param source The register stored. @param base The base. @param offset A multiple of `8` below `32768`. */
  void StoreDouble(A64Register source, A64Register base, std::uint32_t offset);
  /** @brief `stp wt1, wt2, [xn, #offset]`. @param first The register at `offset`. @param second The one four above. @param base The base. @param offset A multiple of `4` below `256`. */
  void StorePairWords(A64Register first, A64Register second, A64Register base, std::uint32_t offset);
  /** @brief `ldp xt1, xt2, [xn, #offset]`. @param first The register from `offset`. @param second The one from eight above. @param base The base. @param offset A multiple of `8` below `512`. */
  void LoadPairDoubles(A64Register first, A64Register second, A64Register base, std::uint32_t offset);
  /** @brief `stp xt1, xt2, [xn, #offset]`. @param first The register at `offset`. @param second The one eight above. @param base The base. @param offset A multiple of `8` below `512`. */
  void StorePairDoubles(A64Register first, A64Register second, A64Register base, std::uint32_t offset);
  /** @brief `stp x29, x30, [sp, #-bytes]!`: opens a frame. @param bytes The frame's size, a multiple of `16` up to `512`. */
  void OpenFrame(std::uint32_t bytes);
  /** @brief `ldp x29, x30, [sp], #bytes`: closes the frame `OpenFrame()` opened. @param bytes The same size. */
  void CloseFrame(std::uint32_t bytes);

  /** @brief Sets `wd` to a constant with `movz` and, where its high half is not `0`, `movk`. @param target The register. @param value The constant. */
  void MoveConstant32(A64Register target, std::uint32_t value);
  /** @brief Sets `xd` to a constant with `movz` and a `movk` for each further half word that is not `0`. @param target The register. @param value The constant. */
  void MoveConstant64(A64Register target, std::uint64_t value);
  /** @brief `mov xd, xm`, as `orr xd, xzr, xm`. @param target The register written. @param source The register read; not the stack pointer. */
  void MoveRegister64(A64Register target, A64Register source);

  /** @brief `add xd, xn, #value`. @param target The register written. @param source The register read, the stack pointer for `31`. @param value Below `4096`. */
  void AddImmediate64(A64Register target, A64Register source, std::uint32_t value);
  /** @brief `add xd, xn, xm`. @param target The register written. @param first The first operand. @param second The second. */
  void AddRegister64(A64Register target, A64Register first, A64Register second);
  /** @brief `add xd, xn, xm, lsl #shift`. @param target The register written. @param first The first operand. @param second The second, shifted. @param shift `0` to `63`. */
  void AddShifted64(A64Register target, A64Register first, A64Register second, std::uint32_t shift);
  /** @brief `sub xd, xn, xm`. @param target The register written. @param first The first operand. @param second The second. */
  void SubtractRegister64(A64Register target, A64Register first, A64Register second);
  /** @brief `add xd, xn, wm, uxtw #shift`. @param target The register written. @param base The 64-bit operand. @param index The 32-bit one, zero-extended. @param shift `0` to `4`. */
  void AddExtendedWord64(A64Register target, A64Register base, A64Register index, std::uint32_t shift);
  /** @brief `add wd, wn, wm, lsl #shift`. @param target The register written. @param first The first operand. @param second The second, shifted. @param shift `0` to `31`. */
  void AddShifted32(A64Register target, A64Register first, A64Register second, std::uint32_t shift);
  /** @brief `adds wd, wn, wm`, which sets the flags. @param target The register written. @param first The first operand. @param second The second. */
  void AddSetFlags32(A64Register target, A64Register first, A64Register second);
  /** @brief `subs wd, wn, wm`, which sets the flags; `cmp` where `target` is `kA64Zero`. @param target The register written. @param first The first operand. @param second The second. */
  void SubtractSetFlags32(A64Register target, A64Register first, A64Register second);
  /** @brief `cmp wn, #value`. @param first The register compared. @param value Below `4096`. */
  void CompareImmediate32(A64Register first, std::uint32_t value);
  /** @brief `cmp xn, xm`. @param first The first operand. @param second The second. */
  void Compare64(A64Register first, A64Register second);
  /** @brief `ands wd, wn, wm`, which sets Z and N from the result. @param target The register written. @param first The first operand. @param second The second. */
  void AndSetFlags32(A64Register target, A64Register first, A64Register second);
  /** @brief `orr wd, wn, wm`. @param target The register written. @param first The first operand. @param second The second. */
  void Or32(A64Register target, A64Register first, A64Register second);
  /** @brief `eor wd, wn, wm, lsl #shift`. @param target The register written. @param first The first operand. @param second The second, shifted. @param shift `0` to `31`. */
  void ExclusiveOrShifted32(A64Register target, A64Register first, A64Register second, std::uint32_t shift);
  /** @brief `ubfx wd, wn, #lsb, #width`, which takes `width` bits from bit `lsb` down to bit `0`. @param target The register written. @param source The register read. @param lsb `0` to `31`. @param width `1` to `32 - lsb`. */
  void ExtractBits32(A64Register target, A64Register source, std::uint32_t lsb, std::uint32_t width);
  /** @brief `rev wd, wn`, which reverses the four bytes. @param target The register written. @param source The register read. */
  void ReverseBytes32(A64Register target, A64Register source);
  /** @brief `rev xd, xn`, which reverses the eight bytes. @param target The register written. @param source The register read. */
  void ReverseBytes64(A64Register target, A64Register source);
  /** @brief `sub wd, wn, wm`, which leaves the flags as they are. @param target The register written. @param first The first operand. @param second The second, subtracted from it. */
  void Subtract32(A64Register target, A64Register first, A64Register second);
  /** @brief `lslv wd, wn, wm`, a shift by `wm` modulo `32`. @param target The register written. @param value The value shifted. @param amount The amount. */
  void ShiftLeftVariable32(A64Register target, A64Register value, A64Register amount);
  /** @brief `and wd, wn, #(2^bits - 1)`, which keeps the low bits. @param target The register written. @param source The register read. @param bits `1` to `31`. */
  void KeepLowBits32(A64Register target, A64Register source, std::uint32_t bits);
  /** @brief `tst wn, #(1 << bit)`, which sets Z where the bit is clear. @param source The register tested. @param bit `0` to `31`. */
  void TestBit32(A64Register source, std::uint32_t bit);
  /**
   * @brief `tst wn, #mask`, where the mask is a run of `count` ones from bit `first` up, wrapping past bit `31` to bit
   *        `0`; it sets Z where every bit of the run is clear.
   * @param source The register tested.
   * @param first The run's lowest bit, `0` to `31`.
   * @param count The run's length, `1` to `31`.
   */
  void TestBits32(A64Register source, std::uint32_t first, std::uint32_t count);
  /** @brief `bfi wd, wn, #bit, #1`, which writes bit `0` of `wn` into bit `bit` of `wd`. @param target The register changed. @param source The register whose bit `0` is taken. @param bit `0` to `31`. */
  void InsertBit32(A64Register target, A64Register source, std::uint32_t bit);
  /** @brief `cset wd, cond`: `1` where the condition holds, `0` otherwise. @param target The register written. @param condition The condition. */
  void SetIf32(A64Register target, A64Condition condition);

  /** @brief `b label`. @param label The label, bound before or after. */
  void Branch(A64Label label);
  /** @brief `b.cond label`. @param condition The condition. @param label The label, within a mebibyte. */
  void BranchIf(A64Condition condition, A64Label label);
  /** @brief `cbnz wt, label`. @param source The register tested. @param label The label, within a mebibyte. */
  void BranchIfNotZero32(A64Register source, A64Label label);
  /** @brief `cbz xt, label`. @param source The register tested. @param label The label, within a mebibyte. */
  void BranchIfZero64(A64Register source, A64Label label);
  /** @brief `blr xn`. @param target The register that holds the function's address. */
  void CallRegister(A64Register target);
  /** @brief `ret`. */
  void Return();

private:
  /** @brief A branch that names a label: the word's index and the label. */
  struct Fixup {
    std::size_t at = 0;   ///< The branch's word index; `0` by default.
    A64Label label;       ///< The label it names.
  };

  /** @brief The index that marks a label as unbound in `m_Labels`: the largest `std::size_t`. */
  static constexpr std::size_t kUnbound = static_cast<std::size_t>(-1);

  /** @brief Appends a branch word and notes that it names `label`. @param word The branch with its offset `0`. @param label The label. */
  void BranchTo(std::uint32_t word, A64Label label);

  std::uint32_t *m_pWords = nullptr;    ///< The buffer; never `nullptr` where the capacity is above `0`; the constructor and `Restart()` set it.
  std::size_t m_Capacity = 0;           ///< How many words the buffer holds; the constructor and `Restart()` set it.
  std::size_t m_Size = 0;               ///< How many words have been appended; `0` at the start.
  bool m_Overflowed = false;            ///< Whether a word did not fit or a label stayed unbound; `false` at the start.
  std::vector<std::size_t> m_Labels;    ///< Each label's word index, or `kUnbound`; none at the start.
  std::vector<Fixup> m_Fixups;          ///< The branches to point at their labels in `Finish()`; none at the start.
};

}  // namespace prvsly::dimension

#endif  // PRVSLY_EMULATOR_DIMENSION_A64_EMITTER_HPP_
