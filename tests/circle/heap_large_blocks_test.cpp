//
// heap_large_blocks_test.cpp
//
// Tests of Circle's heap allocator (lib/heapallocator.cpp) in the pinned
// integration: a freed block
// bigger than the largest bucket is taken again by a later request it is
// big enough for, the smallest such block first, and never by a request a
// bucket serves. Previous frees and allocates the NeXT's memory on every
// restart (memory_init() in third_party/previous/src/cpu/memory.c), so
// without that the heap runs out after a few restarts.
//
// The allocator runs on the host over a buffer of the test's, with stand-ins
// for Circle's spin lock, logger and cache line length (stubs/circle/).
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include <circle/heapallocator.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <memory>

#include "core/testing/check.hpp"

namespace {

using prvsly::test::Check;

constexpr const char *kName = "heap";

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

}  // namespace

/// @brief Circle's assert() calls this when an assertion fails: the test
/// fails with it.
/// @param expression The expression that was false.
/// @param file The file it is in.
/// @param line Its line.
extern "C" void assertion_failed(const char *expression, const char *file, unsigned line) {
  std::fprintf(stderr, "heap_test: assertion failed: %s (%s:%u)\n", expression, file, line);
  std::abort();
}

int main() {
  FreedBlockIsTakenAgain();
  RestartsDoNotRunOut();
  SmallestBlockFirst();
  TooSmallBlockIsLeft();
  BucketRequestLeavesLargeBlocks();
  ReAllocateFreesTheOldBlock();
  BlockKeepsItsRoom();
  return prvsly::test::Finish();
}
