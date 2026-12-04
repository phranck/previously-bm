/**
 * @file a64_emitter_test.cpp
 * @brief Checks every instruction `A64Emitter` writes against the word the LLVM assembler gives for it.
 *
 * Each expected word is what `clang -c -target arm64-apple-macos` assembled from the instruction in its comment, as
 * `objdump -d` showed it. The test runs on every host, as it only compares words.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "emulator/dimension/a64_emitter.hpp"

#include "core/testing/check.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace {

using prvsly::dimension::A64Condition;
using prvsly::dimension::A64Emitter;
using prvsly::dimension::kA64StackPointer;
using prvsly::dimension::kA64Zero;
using prvsly::test::Check;

constexpr const char *kName = "dimension a64 emitter";
/// The words the buffer of each test holds: `64`, more than any test writes.
constexpr std::size_t kCapacity = 64;

/** @brief Checks the loads, stores, frames, moves, arithmetic and calls, each against the assembler's word. */
void TestInstructions() {
  std::array<std::uint32_t, kCapacity> words{};
  A64Emitter emitter{words.data(), words.size()};
  emitter.LoadWord(9, 20, 124);                    // ldr w9, [x20, #124]
  emitter.StoreWord(11, 20, 16380);                // str w11, [x20, #16380]
  emitter.StoreByte(12, 20, 4095);                 // strb w12, [x20, #4095]
  emitter.LoadByte(13, 26, 0);                     // ldrb w13, [x26]
  emitter.LoadDouble(22, 0, 16);                   // ldr x22, [x0, #16]
  emitter.StoreDouble(25, 27, 0);                  // str x25, [x27]
  emitter.StorePairWords(9, 10, 21, 8);            // stp w9, w10, [x21, #8]
  emitter.LoadPairDoubles(19, 20, kA64StackPointer, 16);   // ldp x19, x20, [sp, #16]
  emitter.StorePairDoubles(27, 28, kA64StackPointer, 80);  // stp x27, x28, [sp, #80]
  emitter.OpenFrame(96);                           // stp x29, x30, [sp, #-96]!
  emitter.CloseFrame(96);                          // ldp x29, x30, [sp], #96
  emitter.MoveConstant32(9, 0xabcd1234U);          // movz w9, #0x1234; movk w9, #0xabcd, lsl #16
  emitter.MoveConstant64(16, 0xdeadbeef12345678ULL);  // movz x16, #0x5678 and three movk
  emitter.MoveRegister64(0, 19);                   // mov x0, x19
  emitter.AddImmediate64(29, kA64StackPointer, 0);  // mov x29, sp
  emitter.AddImmediate64(25, 25, 1);               // add x25, x25, #1
  emitter.AddRegister64(9, 19, 20);                // add x9, x19, x20
  emitter.SubtractRegister64(22, 28, 27);          // sub x22, x28, x27
  emitter.AddExtendedWord64(10, 21, 11, 4);        // add x10, x21, w11, uxtw #4
  emitter.AddShifted32(11, 9, 10, 16);             // add w11, w9, w10, lsl #16
  emitter.AddSetFlags32(11, 9, 10);                // adds w11, w9, w10
  emitter.SubtractSetFlags32(11, 9, 10);           // subs w11, w9, w10
  emitter.SubtractSetFlags32(kA64Zero, 9, 10);     // cmp w9, w10
  emitter.CompareImmediate32(12, 4095);            // cmp w12, #4095
  emitter.Compare64(25, 24);                       // cmp x25, x24
  emitter.AndSetFlags32(11, 9, 10);                // ands w11, w9, w10
  emitter.Or32(11, 9, 10);                         // orr w11, w9, w10
  emitter.ShiftLeftVariable32(11, 10, 9);          // lsl w11, w10, w9
  emitter.KeepLowBits32(9, 9, 5);                  // and w9, w9, #0x1f
  emitter.TestBit32(12, 6);                        // tst w12, #0x40
  emitter.InsertBit32(12, 13, 6);                  // bfi w12, w13, #6, #1
  emitter.SetIf32(13, A64Condition::kHigherOrSame);  // cset w13, hs
  emitter.SetIf32(14, A64Condition::kOverflow);    // cset w14, vs
  emitter.CallRegister(16);                        // blr x16
  emitter.Return();                                // ret
  emitter.LoadWordIndexed(11, 15, 14);             // ldr w11, [x15, w14, uxtw]
  emitter.AddShifted64(13, 13, 10, 5);             // add x13, x13, x10, lsl #5
  emitter.ExclusiveOrShifted32(14, 14, 16, 2);     // eor w14, w14, w16, lsl #2
  emitter.ExtractBits32(10, 9, 12, 10);            // ubfx w10, w9, #12, #10
  emitter.ReverseBytes32(11, 11);                  // rev w11, w11
  emitter.TestBits32(14, 12, 22);                  // tst w14, #0xfffff003
  emitter.ReverseBytes64(9, 10);                   // rev x9, x10
  emitter.Subtract32(11, 9, 10);                   // sub w11, w9, w10
  emitter.Finish();
  const std::vector<std::uint32_t> expected{
      0xb9407e89, 0xb93ffe8b, 0x393ffe8c, 0x3940034d, 0xf9400816, 0xf9000379, 0x29012aa9, 0xa94153f3, 0xa90573fb,
      0xa9ba7bfd, 0xa8c67bfd, 0x52824689, 0x72b579a9, 0xd28acf10, 0xf2a24690, 0xf2d7ddf0, 0xf2fbd5b0, 0xaa1303e0,
      0x910003fd, 0x91000739, 0x8b140269, 0xcb1b0396, 0x8b2b52aa, 0x0b0a412b, 0x2b0a012b, 0x6b0a012b, 0x6b0a013f,
      0x713ffd9f, 0xeb18033f, 0x6a0a012b, 0x2a0a012b, 0x1ac9214b, 0x12001129, 0x721a019f, 0x331a01ac, 0x1a9f37ed,
      0x1a9f77ee, 0xd63f0200, 0xd65f03c0, 0xb86e49eb, 0x8b0a15ad, 0x4a1009ce, 0x530c552a, 0x5ac0096b, 0x721455df,
      0xdac00d49, 0x4b0a012b,
  };
  const std::vector<std::uint32_t> written(words.begin(), words.begin() + static_cast<std::ptrdiff_t>(emitter.Size()));
  Check(!emitter.Overflowed() && written == expected, kName, "every load, store, move, arithmetic instruction and call is the assembler's word");
}

/** @brief Checks branches to labels bound before and after them. */
void TestBranches() {
  std::array<std::uint32_t, kCapacity> words{};
  A64Emitter emitter{words.data(), words.size()};
  const auto start = emitter.NewLabel();
  const auto forward = emitter.NewLabel();
  emitter.Bind(start);
  emitter.Branch(forward);                                  // b fwd
  emitter.BranchIf(A64Condition::kNotEqual, start);         // b.ne start
  emitter.BranchIfNotZero32(9, start);                      // cbnz w9, start
  emitter.BranchIfZero64(15, start);                        // cbz x15, start
  emitter.Bind(forward);
  emitter.BranchIf(A64Condition::kHigherOrSame, forward);   // fwd: b.hs fwd
  emitter.Finish();
  const std::vector<std::uint32_t> expected{0x14000004, 0x54ffffe1, 0x35ffffc9, 0xb4ffffaf, 0x54000002};
  const std::vector<std::uint32_t> written(words.begin(), words.begin() + static_cast<std::ptrdiff_t>(emitter.Size()));
  Check(!emitter.Overflowed() && written == expected, kName, "branches reach labels bound before and after them");
}

/** @brief Checks that the emitter writes nothing past its capacity and that an unbound label marks the code overflowed. */
void TestOverflow() {
  /// The capacity of the small buffer: `2` words.
  constexpr std::size_t kSmall = 2;
  /// The word every slot of the small buffer holds beforehand, so a write past the capacity would show: `0xffffffff`.
  constexpr std::uint32_t kUntouched = 0xffffffffU;
  std::array<std::uint32_t, kSmall + 1> words{};
  words.fill(kUntouched);
  A64Emitter full{words.data(), kSmall};
  full.Return();
  full.Return();
  full.Return();
  Check(full.Overflowed() && full.Size() == kSmall + 1 && words.at(kSmall) == kUntouched, kName,
        "a word past the capacity is counted, not written, and marks the code overflowed");
  std::array<std::uint32_t, kCapacity> others{};
  A64Emitter unbound{others.data(), others.size()};
  unbound.Branch(unbound.NewLabel());
  unbound.Finish();
  Check(unbound.Overflowed(), kName, "a label left unbound marks the code overflowed");
}

/** @brief Checks that an emitter started again forgets the words, the labels, the branches and the overflow of its last use. */
void TestRestart() {
  /// The capacity of the buffer the first use overflows: `1` word.
  constexpr std::size_t kTiny = 1;
  std::array<std::uint32_t, kTiny> tiny{};
  A64Emitter emitter{tiny.data(), tiny.size()};
  emitter.Branch(emitter.NewLabel());
  emitter.Return();
  emitter.Finish();
  std::array<std::uint32_t, kCapacity> words{};
  emitter.Restart(words.data(), words.size());
  const bool empty = !emitter.Overflowed() && emitter.Size() == 0;
  const auto label = emitter.NewLabel();
  emitter.Bind(label);
  emitter.BranchIf(A64Condition::kNotEqual, label);  // b.ne .
  emitter.Finish();
  const std::vector<std::uint32_t> expected{0x54000001};
  const std::vector<std::uint32_t> written(words.begin(), words.begin() + static_cast<std::ptrdiff_t>(emitter.Size()));
  Check(empty && label.id == 0 && !emitter.Overflowed() && written == expected, kName,
        "an emitter started again writes as a new one, with its labels counted from the first");
}

}  // namespace

int main() {
  TestInstructions();
  TestBranches();
  TestOverflow();
  TestRestart();
  return prvsly::test::Finish();
}
