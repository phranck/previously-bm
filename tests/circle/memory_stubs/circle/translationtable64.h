/**
 * @file translationtable64.h
 * @brief Stands in for Circle's AArch64 translation table in `tests/circle/memory_sizes_test`.
 *
 * `CMemorySystem` builds the table only with its MMU enabled, which the test
 * does not ask for, so nothing of the stand-in runs. It is there for the
 * calls `lib/memory64.cpp` makes when the MMU is on.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_TESTS_CIRCLE_MEMORY_STUBS_TRANSLATIONTABLE64_H_
#define PRVSLY_TESTS_CIRCLE_MEMORY_STUBS_TRANSLATIONTABLE64_H_

// Circle's own header brings the MMU's register fields with this one, which `lib/memory64.cpp` sets.
#include <circle/armv8mmu.h>
#include <circle/types.h>

/// The index of normal memory in `MAIR_EL1`, as Circle's header defines it: `0`. `CMemorySystem::EnableMMU()` sets it.
#define ATTRINDX_NORMAL 0
/// The index of device memory in `MAIR_EL1`, as Circle's header defines it: `1`.
#define ATTRINDX_DEVICE 1
/// The index of coherent memory in `MAIR_EL1`, as Circle's header defines it: `2`.
#define ATTRINDX_COHERENT 2

/** @brief Circle's translation table, without a table. */
class CTranslationTable {
public:
  /**
   * @brief Builds nothing.
   * @param mem_size The low memory's bytes the table would map.
   */
  explicit CTranslationTable([[maybe_unused]] size_t mem_size) {}

  /**
   * @brief The table's address, which the test never loads.
   * @return `0`.
   */
  uintptr GetBaseAddress() const { return 0; }

  /**
   * @brief Unmaps nothing.
   * @param mem_size_high The high memory's bytes, above which Circle unmaps the pages.
   */
  void UnmapUnusedPages([[maybe_unused]] size_t mem_size_high) {}
};

#endif  // PRVSLY_TESTS_CIRCLE_MEMORY_STUBS_TRANSLATIONTABLE64_H_
