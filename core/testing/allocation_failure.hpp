/**
 * @file allocation_failure.hpp
 * @brief Controls the test replacement for the global allocation operators.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_CORE_TESTING_ALLOCATION_FAILURE_HPP_
#define PRVSLY_CORE_TESTING_ALLOCATION_FAILURE_HPP_

namespace prvsly::test {

/**
 * @brief Enables or disables allocation failure in the linked test program.
 * @param fail `true` to throw `std::bad_alloc` from ordinary `new` and return `nullptr` from `std::nothrow` allocation; `false` to allocate through `std::malloc`.
 */
void SetAllocationFailure(bool fail);

}  // namespace prvsly::test

#endif  // PRVSLY_CORE_TESTING_ALLOCATION_FAILURE_HPP_
