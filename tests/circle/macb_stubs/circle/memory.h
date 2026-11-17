//
// memory.h
//
// Stands in for Circle's `CMemorySystem` in the Pi 5 Ethernet test,
// `tests/circle/macb_tx_ring_test.cpp`, with the coherent memory the driver
// (`lib/macb.cpp`) keeps its buffers and descriptors in. Its slots and its
// page size are Circle's for the Pi 5 (`memory.h`, `memorymap64.h`), so the
// driver's check that everything fits is the board's.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_TESTS_CIRCLE_MACB_STUBS_MEMORY_H_
#define PRVSLY_TESTS_CIRCLE_MACB_STUBS_MEMORY_H_

#include <circle/types.h>

#include <array>
#include <cstddef>

/// @brief The bytes of a page of the coherent region, as Circle's
/// `memorymap64.h` defines it: `0x10000`.
#define PAGE_SIZE 0x10000

/// @brief The first slot of the Ethernet controller's memory, as Circle's
/// `memory.h` numbers it: `4`.
#define COHERENT_SLOT_MACB_START 4

/// @brief Its last slot, as Circle's `memory.h` numbers it: 256 KiB on.
#define COHERENT_SLOT_MACB_END (4 + 256 * 1024 / PAGE_SIZE - 1)

/// @brief The slots of the stand-in's coherent region: up to the one after
/// the Ethernet controller's last, which the driver asks for as the end of its
/// memory.
constexpr std::size_t kTestCoherentSlots = COHERENT_SLOT_MACB_END + 2;

/// @brief The alignment of the stand-in's region: `4096` bytes, more than the
/// controller's descriptors and buffers need. A page of `PAGE_SIZE` is more
/// than the host's linker aligns a section to.
constexpr std::size_t kTestRegionAlignment = 4096;

/// @brief Circle's memory system, reduced to the coherent region.
class CMemorySystem {
 public:
  /// @brief The page of a slot of the coherent region.
  /// @param nSlot The slot, from `0` to `kTestCoherentSlots - 1`.
  /// @return The address of the slot's page, the pages following each other
  /// as on the board, all zero at the program's start.
  static uintptr GetCoherentPage(unsigned nSlot) { return reinterpret_cast<uintptr>(Region().data()) + nSlot * PAGE_SIZE; }

  /// @brief The region itself.
  /// @return The pages of every slot, aligned to `kTestRegionAlignment`.
  static std::array<u8, kTestCoherentSlots * PAGE_SIZE> &Region() {
    alignas(kTestRegionAlignment) static std::array<u8, kTestCoherentSlots * PAGE_SIZE> region{};
    return region;
  }
};

#endif  // PRVSLY_TESTS_CIRCLE_MACB_STUBS_MEMORY_H_
