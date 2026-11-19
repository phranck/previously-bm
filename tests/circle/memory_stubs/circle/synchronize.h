/**
 * @file synchronize.h
 * @brief The barriers and cache maintenance `lib/memory64.cpp` calls, for `tests/circle/memory_sizes_test`.
 *
 * The shared stand-in (`tests/circle/stubs/circle/synchronize.h`) has the
 * barriers the other tests need. `CMemorySystem` also calls the instruction
 * barrier and Circle's data cache maintenance, which run only with its MMU
 * enabled, so on the host they do nothing.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_TESTS_CIRCLE_MEMORY_STUBS_SYNCHRONIZE_H_
#define PRVSLY_TESTS_CIRCLE_MEMORY_STUBS_SYNCHRONIZE_H_

#include "../../stubs/circle/synchronize.h"

/// @brief Circle's instruction barrier, which `CMemorySystem` calls after it changes the MMU; nothing on the host.
inline void InstructionSyncBarrier() {}

/// @brief Circle's clean of the data cache, which `CMemorySystem::Destructor()` calls with the MMU on; nothing on the
/// host.
inline void CleanDataCache() {}

/// @brief Circle's invalidation of the data cache, which `CMemorySystem::Destructor()` calls with the MMU on; nothing
/// on the host.
inline void InvalidateDataCache() {}

#endif  // PRVSLY_TESTS_CIRCLE_MEMORY_STUBS_SYNCHRONIZE_H_
