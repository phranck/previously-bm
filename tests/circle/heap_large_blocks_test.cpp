//
// heap_large_blocks_test.cpp
//
// Tests of Circle's heap allocator (lib/heapallocator.cpp) in the pinned
// integration: a freed block
// bigger than the largest bucket is taken again by a later request it is
// big enough for, the smallest such block first, and never by a request a
// bucket serves. Previous frees and allocates the NeXT's memory on every
// restart (memory_init() in third_party/previous/src/cpu/memory.c), so
// without that the heap runs out after a few restarts. A block freed twice,
// large or small, and memory the heap did not give, are left off its free
// lists and logged, so two later requests never get one block, and a block
// freed before is not reallocated.
//
// The allocator runs on the host over a buffer of the test's, with stand-ins
// for Circle's spin lock, logger and cache line length (stubs/circle/). The
// test builds twice, as `heap_large_blocks_test` with Circle's `assert()`
// checks and as `heap_large_blocks_ndebug_test` with `NDEBUG`.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/heapallocator.h>
#include <circle/logger.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <memory>
#include <string>

#include "core/testing/check.hpp"

namespace {

using prvsly::test::Check;

/// @brief The name the checks print, by the build: `"heap"` with Circle's
/// `assert()` checks, `"heap with NDEBUG"` without them.
#ifdef NDEBUG
constexpr const char *kName = "heap with NDEBUG";
#else
constexpr const char *kName = "heap";
#endif

/// @brief What the allocator's message about a block it does not free or reallocate says.
constexpr const char *kBadFree = "was freed before or is not from this heap";

/// @brief Circle's bucket sizes, from sysconfig.h.
constexpr std::size_t kBucketSizes[] = {HEAP_BLOCK_BUCKET_SIZES};

/// @brief The largest block a bucket serves; anything bigger is a large
/// block.
constexpr std::size_t kLargestBucket = kBucketSizes[std::size(kBucketSizes) - 1];

/// @brief A large block, twice the largest bucket.
constexpr std::size_t kBlock = 2 * kLargestBucket;

/// @brief Room in a heap besides its blocks: the blocks' headers, and less
/// than another block of kBlock.
constexpr std::size_t kSlack = kBlock / 2;

/// @brief A request a bucket serves.
constexpr std::size_t kSmall = 64;

/// @brief Frees what std::aligned_alloc() allocated.
struct FreeDeleter {
  /// @brief Frees MEMORY.
  /// @param memory What std::aligned_alloc() returned.
  void operator()(void *memory) const { std::free(memory); }
};

/// @brief A heap allocator over memory of its own, SIZE bytes.
class TestHeap {
 public:
  /// @brief Sets up a heap of SIZE bytes, which keeps no reserve, so a full
  /// heap returns 0 rather than logging.
  /// @param size The heap's size in bytes, a multiple of HEAP_BLOCK_ALIGN.
  explicit TestHeap(std::size_t size)
      : memory_(static_cast<std::uint8_t *>(std::aligned_alloc(HEAP_BLOCK_ALIGN, size))) {
    if (memory_ == nullptr) {
      std::fprintf(stderr, "heap_test: no memory for a heap of %zu bytes\n", size);
      std::exit(2);
    }
    heap_.Setup(reinterpret_cast<uintptr>(memory_.get()), size, 0);
  }

  /// @brief The allocator under test.
  /// @return It, set up over this heap's memory.
  CHeapAllocator &Allocator() { return heap_; }

 private:
  std::unique_ptr<std::uint8_t, FreeDeleter> memory_;
  CHeapAllocator heap_{"test"};
};

/// @brief Rounds SIZE up to the heap's alignment.
/// @param size A size in bytes.
/// @return The next multiple of HEAP_BLOCK_ALIGN.
constexpr std::size_t Aligned(std::size_t size) {
  return (size + HEAP_BLOCK_ALIGN - 1) / HEAP_BLOCK_ALIGN * HEAP_BLOCK_ALIGN;
}

/// @brief A freed large block is taken again by a request of its size, in
/// a heap with room for only one.
void FreedBlockIsTakenAgain() {
  TestHeap heap(Aligned(kBlock + kSlack));
  void *first = heap.Allocator().Allocate(kBlock);
  heap.Allocator().Free(first);
  void *second = heap.Allocator().Allocate(kBlock);
  Check(first != nullptr && second == first, kName, "a freed large block is taken again");
}

/// @brief Previous's restart: the NeXT's memory, its video memory and a
/// small block freed and allocated again many times, in a heap with room
/// for them once.
void RestartsDoNotRunOut() {
  constexpr int kRestarts = 10;
  constexpr std::size_t kRam = 8 * kBlock;
  TestHeap heap(Aligned(kRam + kBlock + kSmall + kSlack));
  bool every = true;
  for (int restart = 0; restart < kRestarts; restart++) {
    void *ram = heap.Allocator().Allocate(kRam);
    void *video = heap.Allocator().Allocate(kBlock);
    void *small = heap.Allocator().Allocate(kSmall);
    every = every && ram != nullptr && video != nullptr && small != nullptr;
    heap.Allocator().Free(small);
    heap.Allocator().Free(video);
    heap.Allocator().Free(ram);
  }
  Check(every, kName, "ten restarts' memory fits a heap with room for it once");
}

/// @brief Of two freed large blocks, a request takes the smallest one big
/// enough for it.
void SmallestBlockFirst() {
  TestHeap heap(Aligned(3 * kBlock + kSlack));
  void *big = heap.Allocator().Allocate(2 * kBlock);
  void *block = heap.Allocator().Allocate(kBlock);
  heap.Allocator().Free(big);
  heap.Allocator().Free(block);
  Check(heap.Allocator().Allocate(kBlock) == block, kName, "a request takes the smallest freed block it fits");
  Check(heap.Allocator().Allocate(2 * kBlock) == big, kName, "and the next the bigger one");
}

/// @brief A freed large block too small for a request is left for a later
/// one it fits.
void TooSmallBlockIsLeft() {
  TestHeap heap(Aligned(3 * kBlock + kSlack));
  void *block = heap.Allocator().Allocate(kBlock);
  heap.Allocator().Free(block);
  void *bigger = heap.Allocator().Allocate(2 * kBlock);
  Check(bigger != nullptr && bigger != block, kName, "a bigger request leaves a freed block too small for it");
  Check(heap.Allocator().Allocate(kBlock) == block, kName, "which a later request of its size takes");
}

/// @brief A request a bucket serves never takes a freed large block.
void BucketRequestLeavesLargeBlocks() {
  TestHeap heap(Aligned(kBlock + kSmall + kSlack));
  auto *block = static_cast<std::uint8_t *>(heap.Allocator().Allocate(kBlock));
  heap.Allocator().Free(block);
  auto *small = static_cast<std::uint8_t *>(heap.Allocator().Allocate(kSmall));
  bool outside = small != nullptr && (small < block || small >= block + kBlock);
  Check(outside, kName, "a small request does not take a freed large block");
  Check(heap.Allocator().Allocate(kBlock) == block, kName, "which a large request then takes");
}

/// @brief Growing a large block with ReAllocate() frees the old one for a
/// later request.
void ReAllocateFreesTheOldBlock() {
  TestHeap heap(Aligned(3 * kBlock + kSlack));
  void *block = heap.Allocator().Allocate(kBlock);
  void *grown = heap.Allocator().ReAllocate(block, 2 * kBlock);
  Check(grown != nullptr && grown != block, kName, "a large block grown moves");
  Check(heap.Allocator().Allocate(kBlock) == block, kName, "and its old block is taken again");
}

/// @brief A large block keeps all the room it takes from the heap, which is
/// its request rounded up to HEAP_BLOCK_ALIGN, so a later request of that
/// size reuses it and growing into that room keeps it in place.
void BlockKeepsItsRoom() {
  constexpr std::size_t kOdd = kBlock + 1;
  TestHeap reused(Aligned(3 * kBlock + kSlack));
  void *block = reused.Allocator().Allocate(kOdd);
  reused.Allocator().Free(block);
  Check(reused.Allocator().Allocate(Aligned(kOdd)) == block, kName,
        "a request of its rounded up room takes a freed large block");
  TestHeap grown(Aligned(3 * kBlock + kSlack));
  block = grown.Allocator().Allocate(kOdd);
  Check(grown.Allocator().ReAllocate(block, Aligned(kOdd)) == block, kName,
        "a large block grows into its rounded up room in place");
}

/// @brief Whether the allocator logged one message since @p before, and that
/// one names a block it does not free.
/// @param before The logger's count of messages before the free.
/// @return `true` for exactly one new message, which says `kBadFree`.
bool ReportedBadFree(unsigned before) {
  return CLogger::Get()->Written() == before + 1 && CLogger::Get()->Last().find(kBadFree) != std::string::npos;
}

/// @brief A block freed twice is left off the free list and logged, so the
/// next two requests of its size get two blocks: the freed one and another.
/// @param size The block's size: `kBlock` for a large block, `kSmall` for one
/// of a bucket.
/// @param what What the checks call the block.
void SecondFreeIsRefused(std::size_t size, const char *what) {
  TestHeap heap(Aligned(3 * kBlock + kSlack));
  void *block = heap.Allocator().Allocate(size);
  heap.Allocator().Free(block);
  const unsigned before = CLogger::Get()->Written();
  heap.Allocator().Free(block);
  Check(ReportedBadFree(before), kName, (std::string("a second free of a ") + what + " is logged").c_str());
  void *first = heap.Allocator().Allocate(size);
  void *second = heap.Allocator().Allocate(size);
  Check(first == block && second != nullptr && second != first, kName,
        (std::string("and the next two requests of its size get two blocks, ") + what).c_str());
}

/// @brief Memory the heap did not give, whose header holds no magic of the
/// heap's, is left off the free lists and logged.
void ForeignMemoryIsRefused() {
  TestHeap heap(Aligned(kBlock + kSlack));
  alignas(HEAP_BLOCK_ALIGN) std::array<std::uint8_t, sizeof(THeapBlockHeader) + kSmall> foreign{};
  const unsigned before = CLogger::Get()->Written();
  heap.Allocator().Free(foreign.data() + sizeof(THeapBlockHeader));
  Check(ReportedBadFree(before), kName, "freeing memory the heap did not give is logged");
  Check(heap.Allocator().Allocate(kSmall) != foreign.data() + sizeof(THeapBlockHeader), kName,
        "and a later request does not get it");
}

/// @brief A block freed before is not reallocated: the request returns `nullptr` and is logged, and the block, still on its free list, goes to one later request only.
void ReallocationOfAFreedBlockIsRefused() {
  TestHeap heap(Aligned(kBlock + kSlack));
  void *block = heap.Allocator().Allocate(kSmall);
  heap.Allocator().Free(block);
  const unsigned before = CLogger::Get()->Written();
  void *again = heap.Allocator().ReAllocate(block, kSmall / 2);
  Check(again == nullptr && ReportedBadFree(before), kName, "reallocating a block freed before is refused and logged");
  void *first = heap.Allocator().Allocate(kSmall);
  void *second = heap.Allocator().Allocate(kSmall);
  Check(first == block && second != nullptr && second != first, kName, "and the block goes to one later request only");
}

}  // namespace

int main() {
  SecondFreeIsRefused(kBlock, "large block");
  SecondFreeIsRefused(kSmall, "bucket block");
  ForeignMemoryIsRefused();
  ReallocationOfAFreedBlockIsRefused();
  FreedBlockIsTakenAgain();
  RestartsDoNotRunOut();
  SmallestBlockFirst();
  TooSmallBlockIsLeft();
  BucketRequestLeavesLargeBlocks();
  ReAllocateFreesTheOldBlock();
  BlockKeepsItsRoom();
  return prvsly::test::Finish();
}
