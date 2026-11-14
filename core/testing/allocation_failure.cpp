/**
 * @file allocation_failure.cpp
 * @brief Test replacements for the global allocation operators: see `allocation_failure.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/allocation_failure.hpp"

#include <atomic>
#include <cstdlib>
#include <limits>
#include <new>

namespace {

/// A countdown value that leaves allocation enabled indefinitely.
constexpr std::size_t kNoAllocationFailure = std::numeric_limits<std::size_t>::max();

/// Allocations still allowed before failure starts; `kNoAllocationFailure` while disabled.
std::atomic<std::size_t> s_nSuccessfulBeforeFailure{kNoAllocationFailure};

/**
 * @brief Decides whether the next allocation fails and consumes one success if armed.
 * @return `true` once the configured number of successful allocations has passed.
 */
bool AllocationFails() {
  std::size_t remaining = s_nSuccessfulBeforeFailure.load(std::memory_order_acquire);
  while (remaining != kNoAllocationFailure) {
    if (remaining == 0) {
      return true;
    }
    if (s_nSuccessfulBeforeFailure.compare_exchange_weak(remaining, remaining - 1, std::memory_order_acq_rel)) {
      return false;
    }
  }
  return false;
}

/**
 * @brief Allocates for an ordinary throwing `operator new`.
 * @param size The bytes to allocate.
 * @return The allocated bytes.
 * @throws `std::bad_alloc` when failure is enabled or `std::malloc` returns `nullptr`.
 */
void *ThrowingAllocation(std::size_t size) {
  void *memory = AllocationFails() ? nullptr : std::malloc(size);
  if (memory == nullptr) {
    throw std::bad_alloc{};
  }
  return memory;
}

}  // namespace

namespace prvsly::test {

void SetAllocationFailure(bool fail) { s_nSuccessfulBeforeFailure.store(fail ? 0 : kNoAllocationFailure, std::memory_order_release); }

void SetAllocationFailureAfter(std::size_t successful_allocations) { s_nSuccessfulBeforeFailure.store(successful_allocations, std::memory_order_release); }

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
  return AllocationFails() ? nullptr : std::malloc(size);
}

/**
 * @brief Allocates an array without throwing, with the test failure switch.
 * @param size The bytes to allocate.
 * @return `nullptr` when failure is enabled; otherwise the allocated bytes.
 */
void *operator new[](std::size_t size, const std::nothrow_t &) noexcept {
  return AllocationFails() ? nullptr : std::malloc(size);
}
