/**
 * @file heap_array_test.cpp
 * @brief Tests runtime-sized arrays and their controlled allocation failure.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/memory/heap_array.hpp"
#include "core/testing/allocation_failure.hpp"
#include "core/testing/check.hpp"

#include <cstddef>
#include <cstdint>

namespace {

using prvsly::HeapArray;
using prvsly::test::Check;
using prvsly::test::SetAllocationFailure;

constexpr const char *kName = "heap array";

/** @brief Allocates, fills and resets an array normally. */
void TestOrdinaryUse() {
  SetAllocationFailure(false);
  HeapArray<std::uint8_t> array;
  Check(array.Empty() && array.Span().empty(), kName, "an array starts empty");
  Check(array.Allocate(2) && !array.Empty() && array.Span().size() == 2, kName, "an allocated array has its requested size");
  array.Fill(7);
  Check(array.Span().front() == 7 && array.Span().back() == 7, kName, "and is filled before it is read");
  array.Reset();
  Check(array.Empty() && array.Span().empty(), kName, "a reset array is empty again");
  Check(array.Allocate(0) && array.Empty(), kName, "an allocation of zero elements is empty but valid");
}

/** @brief Fails allocation without losing the array's defined empty state. */
void TestFailure() {
  SetAllocationFailure(false);
  HeapArray<std::uint8_t> array;
  Check(array.Allocate(3) && array.Span().size() == 3, kName, "an array exists before its replacement cannot be allocated");
  SetAllocationFailure(true);
  Check(!array.Allocate(4) && array.Empty() && array.Span().empty(), kName, "a failed allocation returns false and leaves an empty array");
  SetAllocationFailure(false);
}

}  // namespace

int main() {
  TestOrdinaryUse();
  TestFailure();
  return prvsly::test::Finish();
}
