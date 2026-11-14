/**
 * @file allocation_failure.cpp
 * @brief Test replacements for the global allocation operators: see `allocation_failure.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/allocation_failure.hpp"

#include <atomic>
#include <cstdlib>
#include <new>

namespace {

/// Whether allocation fails in the linked test program; `false` for ordinary operation.
std::atomic<bool> s_bFail{false};

/**
 * @brief Allocates for an ordinary throwing `operator new`.
 * @param size The bytes to allocate.
 * @return The allocated bytes.
 * @throws `std::bad_alloc` when failure is enabled or `std::malloc` returns `nullptr`.
 */
void *ThrowingAllocation(std::size_t size) {
  void *memory = s_bFail.load(std::memory_order_acquire) ? nullptr : std::malloc(size);
  if (memory == nullptr) {
    throw std::bad_alloc{};
  }
  return memory;
}

}  // namespace

namespace prvsly::test {

void SetAllocationFailure(bool fail) { s_bFail.store(fail, std::memory_order_release); }

}  // namespace prvsly::test

/**
 * @brief Allocates with the test failure switch.
 * @param size The bytes to allocate.
 * @return The allocated bytes, or throws `std::bad_alloc` when failure is enabled.
 */
void *operator new(std::size_t size) { return ThrowingAllocation(size); }

/**
 * @brief Allocates an array with the test failure switch.
 * @param size The bytes to allocate.
 * @return The allocated bytes, or throws `std::bad_alloc` when failure is enabled.
 */
void *operator new[](std::size_t size) { return ThrowingAllocation(size); }

/**
 * @brief Allocates without throwing, with the test failure switch.
 * @param size The bytes to allocate.
 * @return `nullptr` when failure is enabled; otherwise the allocated bytes.
 */
void *operator new(std::size_t size, const std::nothrow_t &) noexcept {
  return s_bFail.load(std::memory_order_acquire) ? nullptr : std::malloc(size);
}

/**
 * @brief Allocates an array without throwing, with the test failure switch.
 * @param size The bytes to allocate.
 * @return `nullptr` when failure is enabled; otherwise the allocated bytes.
 */
void *operator new[](std::size_t size, const std::nothrow_t &) noexcept {
  return s_bFail.load(std::memory_order_acquire) ? nullptr : std::malloc(size);
}
