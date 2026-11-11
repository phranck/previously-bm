//
// synchronize.h
//
// Stands in for Circle's `synchronize.h` in the host tests of
// `tests/circle/`. The heap allocator needs only the cache line length its
// blocks are aligned to, the network code the level its spin locks run at,
// and the property tags the two barriers around the firmware's buffer.
// Circle's own header has the Arm barriers, which the host can't build, so
// the stand-in's are the host's memory fences.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#ifndef PRVSLY_TOOLS_PATCHES_SYNCHRONIZE_H_
#define PRVSLY_TOOLS_PATCHES_SYNCHRONIZE_H_

#include <atomic>

/// @brief Circle's barrier after a write the firmware has to see, here a full
/// fence. `CBcmPropertyTags::GetTags()` calls it once the request is in the
/// buffer.
inline void DataSyncBarrier() { std::atomic_thread_fence(std::memory_order_seq_cst); }

/// @brief Circle's barrier before reading what the firmware wrote, here a full
/// fence. `CBcmPropertyTags::GetTags()` calls it before it reads the answer.
inline void DataMemBarrier() { std::atomic_thread_fence(std::memory_order_seq_cst); }

/// @brief The longest data cache line on AArch64: `64` bytes, as Circle's
/// `synchronize64.h` defines it for the Pi 4 and 5. The heap allocator
/// aligns every block to it and pads each block's header to it
/// (`HEAP_BLOCK_ALIGN` in `include/circle/heapallocator.h`, which also
/// requires at least `16`), so the test's heaps lay their blocks out as
/// the boards' do.
#define DATA_CACHE_LINE_LENGTH_MAX 64

/// @brief An array a DMA controller may use, as Circle's `synchronize64.h`
/// declares one: @p num elements of @p type called @p name, aligned to
/// `DATA_CACHE_LINE_LENGTH_MAX`. Circle also rounds the size up to whole cache
/// lines; the host has no DMA, so the stand-in leaves the size as it is.
/// `CNetBuffer` (`include/circle/net/netbuffer.h`) holds one.
#define DMA_BUFFER(type, name, num) alignas(DATA_CACHE_LINE_LENGTH_MAX) type name[num]

/// @brief The level code runs at in a task, with every interrupt enabled, as
/// Circle's `synchronize.h` names it: `0`. The network layers make their
/// spin locks with it (`CTransportLayer`, `CNetQueue`, `CNetBufferQueue`).
#define TASK_LEVEL 0

/// @brief The level code runs at in an interrupt handler, as Circle's
/// `synchronize.h` names it: `1`. Circle's spin lock takes it when no level
/// is given.
#define IRQ_LEVEL 1

#endif  // PRVSLY_TOOLS_PATCHES_SYNCHRONIZE_H_
