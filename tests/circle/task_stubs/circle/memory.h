/**
 * @file memory.h
 * @brief The heap of Circle's memory system, as a double for task-creation host tests.
 *
 * Circle's own `memory.h` brings page tables and heaps that exist only on a
 * Pi. `lib/sched/task.cpp` takes a checked task's stack from
 * `CMemorySystem::HeapAllocate()` and gives it back with
 * `CMemorySystem::HeapFree()`, and each test that builds it defines both, so
 * the test decides when the heap fails.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_TESTS_CIRCLE_TASK_STUBS_MEMORY_H_
#define PRVSLY_TESTS_CIRCLE_TASK_STUBS_MEMORY_H_

#include <circle/types.h>

/// Circle's heap below 1 GB: `0`. `HEAP_DEFAULT_NEW` names it unless an
/// application chooses another (`circle/sysconfig.h`), so `task.cpp` asks
/// for it.
#define HEAP_LOW 0
/// Circle's heap above 1 GB: `1`.
#define HEAP_HIGH 1
/// Circle's high heap where the Pi has one, and its low heap otherwise: `2`.
#define HEAP_ANY 2

/** @brief The heap functions of Circle's memory system that `task.cpp` calls. */
class CMemorySystem {
public:
  /**
   * @brief Allocates a block, or fails where the test says.
   * @param size The bytes to allocate.
   * @param type The heap: `HEAP_LOW`, `HEAP_HIGH` or `HEAP_ANY`.
   * @return The block; `0` where the test makes the heap fail.
   */
  static void *HeapAllocate(size_t size, int type);

  /**
   * @brief Gives back a block that `HeapAllocate()` returned.
   * @param block The block, not `0`.
   */
  static void HeapFree(void *block);
};

#endif  // PRVSLY_TESTS_CIRCLE_TASK_STUBS_MEMORY_H_
