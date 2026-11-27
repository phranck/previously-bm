//
// frame_walk_test.cpp
//
// Tests of core/profiler/frame_walk.hpp: a walk reads the return addresses along a chain of frame records, the
// innermost first, and ends where its room is full, at a record that is not aligned, at one outside its bounds,
// at one whose caller is not above it, and before a return address that is not an instruction of the code.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/profiler/frame_walk.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace {

using prvsly::profiler::AddressRange;
using prvsly::profiler::kFrameRecordBytes;
using prvsly::profiler::WalkBounds;
using prvsly::profiler::WalkFrames;
using prvsly::test::Check;

constexpr const char *kName = "frame walk";

// A stack of sixteen 64-bit words, which is room for eight frame records.
constexpr std::size_t kStackWords = 16;
// The words between one frame record of the chain and its caller's: a record and two words of the caller's own.
constexpr std::size_t kFrameWords = 4;
// The code the walks here take return addresses from, as a Pi's kernel lies: from `0x80000` up to `0x3abb60`.
constexpr AddressRange kCode{.lowest = 0x0008'0000, .end = 0x003A'BB60};
// The return address of the innermost record; each caller's is one instruction further.
constexpr std::uint64_t kFirstReturn = 0x0012'4668;
// The bytes of an instruction, by which one caller's return address lies past the one before.
constexpr std::uint64_t kInstruction = 4;
// Return addresses no walk keeps: one below the code, as a core's first function finds in its link register; one
// that is not aligned as an instruction is; and one whose low 32 bits lie in the code while the address does not.
constexpr std::uint64_t kBelowTheCode = 0x4C;
constexpr std::uint64_t kNotAnInstruction = kFirstReturn + 2;
constexpr std::uint64_t kBeyond32Bits = 0x0000'0001'0000'0000ULL + kFirstReturn;
// A value no record of the chain holds, which room the walk left alone still has.
constexpr std::uint32_t kUntouched = 0xEEEE'EEEE;
// Room for more return addresses than any chain here has.
constexpr std::size_t kRoom = 8;

/** @brief A stack as the walk finds one: aligned as a stack is, with a chain of frame records on it. */
struct Stack {
  alignas(kFrameRecordBytes) std::array<std::uint64_t, kStackWords> words{};  ///< The stack's words, all `0` at first.

  /**
   * @brief The address of one of its words.
   * @param word The word's index.
   * @return Where it lies in memory.
   */
  [[nodiscard]] std::uintptr_t At(std::size_t word) const {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): the walk takes addresses as numbers
    return reinterpret_cast<std::uintptr_t>(words.data()) + word * sizeof(std::uint64_t);
  }

  /**
   * @brief Bounds over part of it, with `kCode` as the code.
   * @param first The first word a record may lie at.
   * @param end The word after the last one a record may reach.
   * @return Those bounds.
   */
  [[nodiscard]] WalkBounds Bounds(std::size_t first = 0, std::size_t end = kStackWords) const {
    return {.records = {.lowest = At(first), .end = At(end)}, .code = kCode};
  }

  /**
   * @brief Puts a chain of frame records on it, `kFrameWords` apart, the innermost at word `0`.
   * @param records How many, at most four. The outermost one's caller is `0`, as the first function on a stack
   *        has none.
   */
  void Chain(std::size_t records) {
    for (std::size_t record = 0; record < records; ++record) {
      const std::size_t word = record * kFrameWords;
      words.at(word) = record + 1 < records ? At(word + kFrameWords) : 0;
      words.at(word + 1) = kFirstReturn + record * kInstruction;
    }
  }

  /**
   * @brief Sets the return address a record of the chain holds.
   * @param record The record's place in the chain, the innermost `0`.
   * @param address The address.
   */
  void SetReturn(std::size_t record, std::uint64_t address) { words.at(record * kFrameWords + 1) = address; }
};

/**
 * @brief The return address a chain's record holds, as a sample keeps it.
 * @param record The record's place in the chain, the innermost `0`.
 * @return Its 32 bits.
 */
constexpr std::uint32_t Kept(std::size_t record) { return static_cast<std::uint32_t>(kFirstReturn + record * kInstruction); }

}  // namespace

int main() {
  constexpr std::size_t kRecords = 3;
  Stack stack;
  stack.Chain(kRecords);
  std::array<std::uint32_t, kRoom> addresses{};
  addresses.fill(kUntouched);
  Check(WalkFrames(stack.At(0), stack.Bounds(), addresses) == kRecords && addresses[0] == Kept(0) &&
            addresses[1] == Kept(1) && addresses[2] == Kept(2) && addresses[3] == kUntouched,
        kName, "a chain gives its return addresses, the innermost first, and ends at the record without a caller");

  std::array<std::uint32_t, kRecords - 1> small{};
  Check(WalkFrames(stack.At(0), stack.Bounds(), small) == small.size() && small.back() == Kept(1), kName,
        "it reads no more than its room takes");
  Check(WalkFrames(stack.At(0), stack.Bounds(), {}) == 0, kName, "and nothing without room");

  Check(WalkFrames(stack.At(0) + sizeof(std::uint64_t), stack.Bounds(), addresses) == 0, kName,
        "a frame pointer that is not aligned as a stack is gives nothing");
  Check(WalkFrames(0, stack.Bounds(), addresses) == 0 && WalkFrames(stack.At(kStackWords), stack.Bounds(), addresses) == 0,
        kName, "nor does one below the bounds or at their end");
  Check(WalkFrames(stack.At(0), stack.Bounds(0, 1), addresses) == 0 && WalkFrames(stack.At(0), WalkBounds{}, addresses) == 0,
        kName, "nor one whose record would reach past them, or any without bounds");

  // The innermost record's caller lies past the bounds that end after the second record.
  Check(WalkFrames(stack.At(0), stack.Bounds(0, 2 * kFrameWords), addresses) == 2, kName,
        "the walk ends at a caller outside the bounds");

  WalkBounds without_code = stack.Bounds();
  without_code.code = {};
  Check(WalkFrames(stack.At(0), without_code, addresses) == 0, kName, "a walk without code keeps no return address");

  addresses.fill(kUntouched);
  stack.SetReturn(kRecords - 1, kBelowTheCode);
  Check(WalkFrames(stack.At(0), stack.Bounds(), addresses) == kRecords - 1 && addresses[kRecords - 1] == kUntouched,
        kName, "a return address below the code ends the walk and is not kept");
  stack.SetReturn(kRecords - 1, kCode.end);
  Check(WalkFrames(stack.At(0), stack.Bounds(), addresses) == kRecords - 1, kName, "and so does one at the code's end");
  stack.SetReturn(0, kBeyond32Bits);
  Check(WalkFrames(stack.At(0), stack.Bounds(), addresses) == 0, kName,
        "and one whose low 32 bits alone would lie in the code");
  stack.SetReturn(0, kNotAnInstruction);
  Check(WalkFrames(stack.At(0), stack.Bounds(), addresses) == 0, kName,
        "and one that is not aligned as an instruction is");

  Stack loop;
  loop.Chain(2);
  loop.words.at(kFrameWords) = loop.At(0);
  Check(WalkFrames(loop.At(0), loop.Bounds(), addresses) == 2, kName,
        "a record whose caller is below it is the last one read");
  loop.words.at(0) = loop.At(0);
  Check(WalkFrames(loop.At(0), loop.Bounds(), addresses) == 1, kName, "and so is one that names itself");
  return prvsly::test::Finish();
}
