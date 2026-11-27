//
// synchronize.h
//
// Stands in for Circle's `synchronize.h` in the host tests of
// `tests/circle/`. The heap allocator needs only the cache line length its
// blocks are aligned to, the network code the level its spin locks run at,
// and the property tags the barriers around the firmware's buffer and around
// their note that a core is in a request, the level they are called at, and
// the critical section around their note of a call refused at `FIQ_LEVEL`.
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

/// @brief Circle's barrier that keeps the compiler from moving memory accesses
/// across it, here a fence for the calling thread alone, as an interrupt
/// handler runs on the core it interrupted. `CBcmPropertyTags::GetTags()`
/// calls it after it notes that its core is in a request and before it clears
/// that note.
inline void CompilerBarrier() { std::atomic_signal_fence(std::memory_order_seq_cst); }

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

/// @brief The level code runs at in a fast interrupt handler, as Circle's
/// `synchronize.h` names it: `2`.
#define FIQ_LEVEL 2

/// The level `CurrentExecutionLevel()` reports on the calling thread, which
/// stands for a core: `TASK_LEVEL`, `IRQ_LEVEL` or `FIQ_LEVEL`; `TASK_LEVEL`
/// by default. The property tag test sets it to stand for an interrupt
/// handler, or for a task with its interrupts disabled.
inline thread_local unsigned g_nExecutionLevel = TASK_LEVEL;

/// @brief Circle's `CurrentExecutionLevel()`, which reads the interrupt masks
/// of the calling core. `CBcmPropertyTags::GetTags()` asks it whether it may
/// log a call it refuses, which it does below `FIQ_LEVEL`.
/// @return `g_nExecutionLevel` of the calling thread.
inline unsigned CurrentExecutionLevel() { return g_nExecutionLevel; }

/// @brief Circle's `EnterCritical()`, which masks the calling core's
/// interrupts up to @p targetLevel until `LeaveCritical()`. The host has no
/// interrupts, and a test's interrupt handler runs only where the test calls
/// it, so the stand-in does nothing. `CBcmPropertyTags::GetTags()` takes its
/// note of a call refused at `FIQ_LEVEL` inside one.
/// @param targetLevel `IRQ_LEVEL`, the default as in Circle, or `FIQ_LEVEL`.
inline void EnterCritical([[maybe_unused]] unsigned targetLevel = IRQ_LEVEL) {}

/// @brief Circle's `LeaveCritical()`, which restores the interrupt masks the
/// matching `EnterCritical()` found; here nothing, as that one does nothing.
inline void LeaveCritical() {}

#endif  // PRVSLY_TOOLS_PATCHES_SYNCHRONIZE_H_
