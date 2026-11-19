/**
 * @file bcmpropertytags.h
 * @brief Stands in for Circle's property tags in `tests/circle/memory_sizes_test`.
 *
 * `CMemorySystem` asks the firmware for the ARM's memory below 1 GB with
 * `PROPTAG_GET_ARM_MEMORY`. The stand-in answers with the base `0` and the
 * bytes `g_nArmMemoryBytes` holds.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_TESTS_CIRCLE_MEMORY_STUBS_BCMPROPERTYTAGS_H_
#define PRVSLY_TESTS_CIRCLE_MEMORY_STUBS_BCMPROPERTYTAGS_H_

#include <circle/types.h>

/// The tag that asks for the ARM's memory, as Circle's `bcmpropertytags.h` defines it: `0x00010005`.
#define PROPTAG_GET_ARM_MEMORY 0x00010005

/// The ARM's memory below 1 GB the firmware reports, in bytes: `1020` MiB, which a Raspberry Pi 5 with
/// 8 GB reports with the firmware's default share for the GPU.
inline u32 g_nArmMemoryBytes = 1020U * 1024U * 1024U;

/** @brief The answer to `PROPTAG_GET_ARM_MEMORY`, without the tag's header Circle puts in front. */
struct TPropertyTagMemory {
  u32 nBaseAddress = 0;  ///< Where the ARM's memory starts; `0` by default, as Circle requires.
  u32 nSize = 0;         ///< Its bytes; `0` by default.
};

/** @brief Circle's property tags, answering only `PROPTAG_GET_ARM_MEMORY`. */
class CBcmPropertyTags {
public:
  /**
   * @brief Takes the flag Circle's constructor takes.
   * @param early_use `TRUE` where Circle asks before its interrupts run, as `CMemorySystem` does.
   */
  explicit CBcmPropertyTags([[maybe_unused]] boolean early_use = FALSE) {}

  /**
   * @brief Answers a tag.
   * @param tag_id The tag; only `PROPTAG_GET_ARM_MEMORY` gets an answer.
   * @param tag The answer's place, a `TPropertyTagMemory`.
   * @param tag_size Its bytes.
   * @return `TRUE` with base `0` and `g_nArmMemoryBytes` for `PROPTAG_GET_ARM_MEMORY`, `FALSE` for any other tag.
   */
  boolean GetTag(u32 tag_id, void *tag, [[maybe_unused]] unsigned tag_size) {
    if (tag_id != PROPTAG_GET_ARM_MEMORY) {
      return FALSE;
    }
    auto *memory = static_cast<TPropertyTagMemory *>(tag);
    memory->nBaseAddress = 0;
    memory->nSize = g_nArmMemoryBytes;
    return TRUE;
  }
};

#endif  // PRVSLY_TESTS_CIRCLE_MEMORY_STUBS_BCMPROPERTYTAGS_H_
