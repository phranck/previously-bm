/**
 * @file pageallocator.h
 * @brief Stands in for Circle's page allocator in `tests/circle/memory_sizes_test`.
 *
 * `CMemorySystem` sets up its page allocator behind the low heap. The test
 * reads only the heaps' sizes, so the stand-in takes the setup and hands out
 * no page.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_TESTS_CIRCLE_MEMORY_STUBS_PAGEALLOCATOR_H_
#define PRVSLY_TESTS_CIRCLE_MEMORY_STUBS_PAGEALLOCATOR_H_

#include <circle/types.h>

/** @brief Circle's page allocator, reduced to taking its setup. */
class CPageAllocator {
public:
  /**
   * @brief Takes the pages' place and size, which the test does not read.
   * @param base The first page's address.
   * @param size The pages' bytes.
   */
  void Setup([[maybe_unused]] uintptr base, [[maybe_unused]] size_t size) {}

  /**
   * @brief Hands out no page.
   * @return `nullptr`.
   */
  void *Allocate() { return nullptr; }

  /**
   * @brief Takes nothing back, since nothing was handed out.
   * @param page The page.
   */
  void Free([[maybe_unused]] void *page) {}
};

#endif  // PRVSLY_TESTS_CIRCLE_MEMORY_STUBS_PAGEALLOCATOR_H_
