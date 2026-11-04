/**
 * @file dma.hpp
 * @brief Memory the display hardware reads.
 *
 * Blocks of Circle's heap below 1 GB, their ARM addresses, and writing
 * what the ARM drew from its cache to memory before the HVS reads it.
 * The Pi 4's picture buffers come from here (`DisplayCore::AllocateFromHeap`),
 * and the Pi 5's too, unless its HVS reads the ARM's memory only through the
 * firmware's framebuffer, which then holds them (`pi5/display_driver.cpp`).
 *
 * Sources: Circle, `include/circle/memory.h` (`HeapAllocate()`, `HEAP_DMA30`,
 * memory below 1 GB, `HeapFree()`); `include/circle/synchronize64.h`
 * (`CleanAndInvalidateDataCacheRange()`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_DMA_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_DMA_HPP_

#include <circle/memory.h>
#include <circle/synchronize.h>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

namespace kms {

/**
 * @brief The ARM address of pixels.
 *
 * The memory below 1 GB is identity mapped, so it is where the hardware
 * finds them too, and the cache maintenance takes it as a number.
 *
 * @param pixels The first pixel.
 * @return Its address. The Pi 4 turns it into a bus address for its HVS;
 *         the Pi 5's HVS reads it as it is, or measures a buffer in the
 *         firmware's framebuffer from it.
 */
inline std::uintptr_t ArmAddress(const std::uint32_t *pixels) {
  return reinterpret_cast<std::uintptr_t>(pixels);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): see above
}

/**
 * @brief Writes pixels from the cache to memory, and drops them from the
 *        cache.
 *
 * The double buffering does it for the lines drawn before each flip, and
 * for new buffers once they are black (`frames.hpp`).
 *
 * @param pixels The pixels; none writes nothing.
 */
inline void CleanCache(std::span<const std::uint32_t> pixels) {
  CleanAndInvalidateDataCacheRange(ArmAddress(pixels.data()), pixels.size_bytes());
}

/** @brief Frees a block of Circle's heap. */
struct HeapDeleter {
  /**
   * @brief Frees the block.
   * @param block The block, from `AllocateDma()`.
   */
  void operator()(void *block) const { CMemorySystem::HeapFree(block); }
};

/// A block of Circle's heap, freed when it goes; empty if the allocation
/// failed.
using HeapBlock = std::unique_ptr<void, HeapDeleter>;

/**
 * @brief Memory the display hardware can read.
 * @param bytes The block's size, any.
 * @return A block below 1 GB (`HEAP_DMA30`); empty if there isn't that much.
 */
inline HeapBlock AllocateDma(std::size_t bytes) { return HeapBlock{CMemorySystem::HeapAllocate(bytes, HEAP_DMA30)}; }

/**
 * @brief A block as pixels.
 * @param block The block.
 * @param words Its 32-bit pixels, which the block has to hold.
 * @return The pixels; empty for an empty block.
 */
inline std::span<std::uint32_t> Pixels(const HeapBlock &block, std::size_t words) {
  if (!block) {
    return {};
  }
  return {static_cast<std::uint32_t *>(block.get()), words};
}

}  // namespace kms

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_DISPLAY_DMA_HPP_
