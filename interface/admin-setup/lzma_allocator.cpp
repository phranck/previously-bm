/**
 * @file lzma_allocator.cpp
 * @brief The memory the LZMA SDK's decoder asks for: see `lzma_allocator.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-setup/lzma_allocator.hpp"

#include <cstddef>
#include <new>

namespace prvsly::admin {

namespace {

/**
 * @brief Allocates memory for the decoder.
 * @param allocator The allocator the decoder was given, unused.
 * @param bytes What it asks for, any number.
 * @return The memory, uninitialized; `nullptr` if the heap has not that much free.
 */
void *AllocateForLzma([[maybe_unused]] ISzAllocPtr allocator, std::size_t bytes) { return ::operator new(bytes, std::nothrow); }

/**
 * @brief Frees memory `AllocateForLzma()` gave the decoder.
 * @param allocator The allocator the decoder was given, unused.
 * @param address The memory; `nullptr`, which the decoder passes for nothing allocated, frees nothing.
 */
void FreeForLzma([[maybe_unused]] ISzAllocPtr allocator, void *address) { ::operator delete(address); }

}  // namespace

const ISzAlloc kLzmaAllocator{.Alloc = AllocateForLzma, .Free = FreeForLzma};

}  // namespace prvsly::admin
