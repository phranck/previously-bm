//
// memory.h
//
// Stands in for Circle's `CMemorySystem` in the property tag test,
// `tests/circle/property_tags_two_cores_test.cpp`, with the one page of
// coherent memory that `CBcmPropertyTags::GetTags()` puts its requests in
// (`lib/bcmpropertytags.cpp`). As on the board, every caller gets the same
// page, whichever thread it runs on.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_TESTS_CIRCLE_PROPERTY_STUBS_MEMORY_H_
#define PRVSLY_TESTS_CIRCLE_PROPERTY_STUBS_MEMORY_H_

#include <circle/types.h>

#include <array>

/// @brief The slot of the property tags' page in the coherent region, as
/// Circle's `memory.h` numbers it: `0`.
#define COHERENT_SLOT_PROP_MAILBOX 0

/// @brief The bytes of one page of the coherent region: `4096`, Circle's
/// `PAGE_SIZE` on the Pi 4 and 5.
constexpr unsigned kCoherentPageBytes = 4096;

/// @brief Circle's memory system, reduced to the coherent page of the
/// property tags.
class CMemorySystem {
 public:
  /// @brief The page of a slot of the coherent region.
  /// @param nSlot The slot; only `COHERENT_SLOT_PROP_MAILBOX` has a page here.
  /// @return The address of the one page every caller shares, zeroed at the
  /// program's start.
  static uintptr GetCoherentPage([[maybe_unused]] unsigned nSlot) {
    return reinterpret_cast<uintptr>(Page().data());
  }

  /// @brief The page itself, for the stand-in firmware of the test.
  /// @return The page, aligned as a page is.
  static std::array<u8, kCoherentPageBytes> &Page() {
    alignas(kCoherentPageBytes) static std::array<u8, kCoherentPageBytes> page{};
    return page;
  }
};

#endif  // PRVSLY_TESTS_CIRCLE_PROPERTY_STUBS_MEMORY_H_
