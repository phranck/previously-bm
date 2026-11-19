/**
 * @file memory.h
 * @brief The heap of Circle's memory system, as a double for the host tests whose Circle code takes memory from it.
 *
 * Circle's own `memory.h` brings page tables and heaps that exist only on a
 * Pi. `lib/sched/task.cpp` takes every task's stack from
 * `CMemorySystem::HeapAllocate()` and gives it back with
 * `CMemorySystem::HeapFree()`, and `addon/fatfs/diskio.cpp` takes a drive's
 * read-ahead buffer from `CMemorySystem::HeapAllocate()`. Each test that
 * builds one of them defines what that code calls, so the test decides when
 * the heap fails.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_TESTS_CIRCLE_HEAP_STUBS_MEMORY_H_
#define PRVSLY_TESTS_CIRCLE_HEAP_STUBS_MEMORY_H_

#include <circle/types.h>

/// Circle's heap below 1 GB: `0`. `HEAP_DEFAULT_NEW` names it unless an
/// application chooses another (`circle/sysconfig.h`), so `task.cpp` and
/// `diskio.cpp` ask for it.
#define HEAP_LOW 0
/// Circle's heap above 1 GB: `1`.
#define HEAP_HIGH 1
/// Circle's high heap where the Pi has one, and its low heap otherwise: `2`.
#define HEAP_ANY 2

/** @brief The heap functions of Circle's memory system that `task.cpp` and `diskio.cpp` call. */
class CMemorySystem {
public:
  /**
   * @brief Allocates a block, or fails where the test says.
   * @param size The bytes to allocate.
   * @param type The heap: `HEAP_LOW`, `HEAP_HIGH` or `HEAP_ANY`.
   * @param may_fail `TRUE` where the caller handles `0`, which Circle's heap then
   *        returns without taking its reserve, as `task.cpp` asks for every
   *        task's stack; `FALSE`, the default, where a full heap reports itself
   *        first, with a panic below `STDLIB_SUPPORT` `3`.
   * @return The block; `0` where the test makes the heap fail.
   */
  static void *HeapAllocate(size_t size, int type, boolean may_fail = FALSE);

  /**
   * @brief Gives back a block that `HeapAllocate()` returned.
   * @param block The block, not `0`.
   */
  static void HeapFree(void *block);
};

#endif  // PRVSLY_TESTS_CIRCLE_HEAP_STUBS_MEMORY_H_
