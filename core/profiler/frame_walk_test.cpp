//
// frame_walk_test.cpp
//
// Tests of core/profiler/frame_walk.hpp: a walk reads the return addresses along a chain of frame records, the
// innermost first, and ends where its room is full, at a record that is not aligned, at one outside its bounds,
// and at one whose caller is not above it.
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

using prvsly::profiler::kFrameRecordBytes;
using prvsly::profiler::WalkBounds;
using prvsly::profiler::WalkFrames;
using prvsly::test::Check;

constexpr const char *kName = "frame walk";

// A stack of sixteen 64-bit words, which is room for eight frame records.
constexpr std::size_t kStackWords = 16;
// The words between one frame record of the chain and its caller's: a record and two words of the caller's own.
constexpr std::size_t kFrameWords = 4;
// The return address of the innermost record; each caller's is one more. They need more than 32 bits, of which a
// sample keeps the low 32.
constexpr std::uint64_t kFirstReturn = 0x0000'0001'0012'4668ULL;
constexpr std::uint32_t kFirstReturnKept = 0x0012'4668;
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
   * @brief Its bounds.
   * @return The memory from its first word to its last.
   */
  [[nodiscard]] WalkBounds Bounds() const { return {.lowest = At(0), .end = At(kStackWords)}; }

  /**
   * @brief Puts a chain of frame records on it, `kFrameWords` apart, the innermost at word `0`.
   * @param records How many, at most four. The outermost one's caller is `0`, as the first function on a stack
   *        has none.
   */
  void Chain(std::size_t records) {
    for (std::size_t record = 0; record < records; ++record) {
      const std::size_t word = record * kFrameWords;
      words.at(word) = record + 1 < records ? At(word + kFrameWords) : 0;
      words.at(word + 1) = kFirstReturn + record;
    }
  }
};

}  // namespace

int main() {
  constexpr std::size_t kRecords = 3;
  Stack stack;
  stack.Chain(kRecords);
  std::array<std::uint32_t, kRoom> addresses{};
  addresses.fill(kUntouched);
  Check(WalkFrames(stack.At(0), stack.Bounds(), addresses) == kRecords && addresses[0] == kFirstReturnKept &&
            addresses[1] == kFirstReturnKept + 1 && addresses[2] == kFirstReturnKept + 2 && addresses[3] == kUntouched,
        kName, "a chain gives its return addresses, the innermost first, and ends at the record without a caller");

  std::array<std::uint32_t, kRecords - 1> small{};
  Check(WalkFrames(stack.At(0), stack.Bounds(), small) == small.size() && small.back() == kFirstReturnKept + 1, kName,
        "it reads no more than its room takes");
  Check(WalkFrames(stack.At(0), stack.Bounds(), {}) == 0, kName, "and nothing without room");

  Check(WalkFrames(stack.At(0) + sizeof(std::uint64_t), stack.Bounds(), addresses) == 0, kName,
        "a frame pointer that is not aligned as a stack is gives nothing");
  Check(WalkFrames(0, stack.Bounds(), addresses) == 0 && WalkFrames(stack.At(kStackWords), stack.Bounds(), addresses) == 0,
        kName, "nor does one below the bounds or at their end");
  const WalkBounds short_of_one{.lowest = stack.At(0), .end = stack.At(1)};
  Check(WalkFrames(stack.At(0), short_of_one, addresses) == 0 && WalkFrames(stack.At(0), WalkBounds{}, addresses) == 0, kName,
        "nor one whose record would reach past them, or any without bounds");

  // The innermost record's caller lies past the bounds that end after the second record.
  const WalkBounds two_records{.lowest = stack.At(0), .end = stack.At(2 * kFrameWords)};
  Check(WalkFrames(stack.At(0), two_records, addresses) == 2, kName, "the walk ends at a caller outside the bounds");

  Stack loop;
  loop.Chain(2);
  loop.words.at(kFrameWords) = loop.At(0);
  Check(WalkFrames(loop.At(0), loop.Bounds(), addresses) == 2, kName,
        "a record whose caller is below it is the last one read");
  loop.words.at(0) = loop.At(0);
  Check(WalkFrames(loop.At(0), loop.Bounds(), addresses) == 1, kName, "and so is one that names itself");
  return prvsly::test::Finish();
}
