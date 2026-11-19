/**
 * @file heapallocator.h
 * @brief Stands in for Circle's heap allocator in `tests/circle/memory_sizes_test`.
 *
 * `CMemorySystem` (`lib/memory64.cpp`) sets up its low and its high heap
 * with `CHeapAllocator::Setup()`. The stand-in only notes where each heap
 * starts and how large it is, so the test reads the sizes Circle computed
 * without any memory of the host being handed out.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_TESTS_CIRCLE_MEMORY_STUBS_HEAPALLOCATOR_H_
#define PRVSLY_TESTS_CIRCLE_MEMORY_STUBS_HEAPALLOCATOR_H_

#include <circle/types.h>

#include <cstring>

/** @brief Where one heap was set up and with how many bytes. */
struct THeapSetup {
  const char *name = nullptr;  ///< The heap's name as Circle gives it, `"heaplow"` or `"heaphigh"`; none by default.
  uintptr base = 0;            ///< The heap's first address; `0` by default.
  size_t size = 0;             ///< The heap's bytes; `0` by default, which is no heap.
};

/// The most heaps `CMemorySystem` sets up: `2`, its low and its high heap.
inline constexpr unsigned kHeapSetupsMax = 2;

/// The heaps set up since the test last cleared `g_nHeapSetups`, in their order; empty at the start.
inline THeapSetup g_HeapSetups[kHeapSetupsMax];

/// How many entries of `g_HeapSetups` hold a heap: `0` to `kHeapSetupsMax`; `0` at the start.
inline unsigned g_nHeapSetups = 0;

/**
 * @brief The setup of the heap called @p name since `g_nHeapSetups` was last cleared.
 * @param name `"heaplow"` or `"heaphigh"`.
 * @return Its entry of `g_HeapSetups`, or `nullptr` where no such heap was set up.
 */
inline const THeapSetup *FindHeapSetup(const char *name) {
  for (unsigned index = 0; index < g_nHeapSetups; index++) {
    if (std::strcmp(g_HeapSetups[index].name, name) == 0) {
      return &g_HeapSetups[index];
    }
  }
  return nullptr;
}

/** @brief Circle's heap allocator, reduced to noting its setup in `g_HeapSetups`. */
class CHeapAllocator {
public:
  /**
   * @brief Names the heap, as Circle's allocator does.
   * @param name The name `Setup()` notes, which outlives the allocator.
   */
  explicit CHeapAllocator(const char *name) : m_pName(name) {}

  /**
   * @brief Notes the heap's start and size in `g_HeapSetups`.
   * @param base The heap's first address.
   * @param size Its bytes.
   * @param reserve The bytes Circle keeps back for a panic message; not noted.
   */
  void Setup(uintptr base, size_t size, [[maybe_unused]] size_t reserve) {
    if (g_nHeapSetups < kHeapSetupsMax) {
      g_HeapSetups[g_nHeapSetups++] = {m_pName, base, size};
    }
  }

  /**
   * @brief Hands out nothing, since the test allocates no block.
   * @param size The bytes asked for.
   * @param may_fail Whether the caller handles `0`.
   * @return `nullptr`.
   */
  void *Allocate([[maybe_unused]] size_t size, [[maybe_unused]] boolean may_fail = FALSE) { return nullptr; }

  /**
   * @brief Hands out nothing, since the test allocates no block.
   * @param block The block to grow or shrink.
   * @param size The bytes asked for.
   * @return `nullptr`.
   */
  void *ReAllocate([[maybe_unused]] void *block, [[maybe_unused]] size_t size) { return nullptr; }

  /**
   * @brief Takes nothing back, since nothing was handed out.
   * @param block The block.
   */
  void Free([[maybe_unused]] void *block) {}

  /**
   * @brief The heap's free bytes, which the test does not read.
   * @return `0`.
   */
  size_t GetFreeSpace() const { return 0; }

private:
  const char *m_pName;  ///< The name `Setup()` notes, as the constructor was given it.
};

#endif  // PRVSLY_TESTS_CIRCLE_MEMORY_STUBS_HEAPALLOCATOR_H_
