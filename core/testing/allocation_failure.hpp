/**
 * @file allocation_failure.hpp
 * @brief Controls the test replacement for the global allocation operators.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_TESTING_ALLOCATION_FAILURE_HPP_
#define PRVSLY_CORE_TESTING_ALLOCATION_FAILURE_HPP_

#include <cstddef>

namespace prvsly::test {

/**
 * @brief Enables or disables allocation failure in the linked test program.
 * @param fail `true` to throw `std::bad_alloc` from ordinary `new` and return `nullptr` from `std::nothrow` allocation; `false` to allocate through `std::malloc`.
 */
void SetAllocationFailure(bool fail);

/**
 * @brief Allows a number of allocations before every later allocation fails.
 * @param successful_allocations How many ordinary or nothrow allocations may succeed before failure begins.
 */
void SetAllocationFailureAfter(std::size_t successful_allocations);

}  // namespace prvsly::test

#endif  // PRVSLY_CORE_TESTING_ALLOCATION_FAILURE_HPP_
