/**
 * @file next_ram.cpp
 * @brief The RAM Previous holds for the NeXT, kept as Previous allocates and frees it and told to the admin.
 *
 * Previous tells it on the emulator's thread (`prvsly_next_ram_allocated()`,
 * `patches/previous/ram_allocated_hook.diff`), and the admin asks for it
 * from wherever its task runs (`prvsly_next_ram_megabytes()`), so the size is
 * one atomic word. `next_ram_test.cpp` tests it on the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/memory/megabytes.hpp"
#include "emulator/previous/host/prefix.h"
#include "emulator/previous/machine/next_machine.h"

#include <atomic>
#include <cstdint>

namespace {

/**
 * @brief The bytes of the NeXT's RAM Previous holds.
 * @return The one word that keeps them: `0` at the start and while Previous holds none, else the bytes it last told.
 */
std::atomic<std::uint32_t> &RamBytes() {
  static std::atomic<std::uint32_t> bytes{0};
  return bytes;
}

}  // namespace

extern "C" {

void prvsly_next_ram_allocated(uint32_t bytes) { RamBytes().store(bytes, std::memory_order_relaxed); }

unsigned prvsly_next_ram_megabytes() { return prvsly::WholeMegabytes(RamBytes().load(std::memory_order_relaxed)); }

}  // extern "C"
