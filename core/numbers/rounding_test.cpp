//
// rounding_test.cpp
//
// Tests of core/numbers/rounding.hpp: division rounded up, and rounding up
// and down to a multiple, exact and in between, and at the top of the
// type's range, where adding before dividing would wrap.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/numbers/rounding.hpp"
#include "core/testing/check.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>

namespace {

using prvsly::test::Check;

constexpr const char *kName = "rounding";

void TestDivide() {
  using prvsly::DivideRoundingUp;
  Check(DivideRoundingUp(0U, 4U) == 0, kName, "0 / 4 is 0");
  Check(DivideRoundingUp(1U, 4U) == 1, kName, "1 / 4 rounds up to 1");
  Check(DivideRoundingUp(8U, 4U) == 2, kName, "8 / 4 is exactly 2");
  Check(DivideRoundingUp(9U, 4U) == 3, kName, "9 / 4 rounds up to 3");
  constexpr std::uint32_t kTop = std::numeric_limits<std::uint32_t>::max();
  Check(DivideRoundingUp(kTop, std::uint32_t{2}) == std::uint32_t{1} << 31U, kName,
        "the largest 32-bit number / 2 rounds up without wrapping");
}

void TestMultiple() {
  using prvsly::RoundUpToMultiple;
  Check(RoundUpToMultiple(1920U, 16U) == 1920, kName, "1920 is a multiple of 16");
  Check(RoundUpToMultiple(1921U, 16U) == 1936, kName, "1921 rounds up to 1936");
  Check(RoundUpToMultiple(std::size_t{1}, std::size_t{4096}) == 4096, kName, "1 byte takes a 4 KB page");
  Check(RoundUpToMultiple(0U, 64U) == 0, kName, "0 stays 0");
}

void TestDown() {
  using prvsly::RoundDownToMultiple;
  Check(RoundDownToMultiple(998U, 16U) == 992, kName, "998 rounds down to 992");
  Check(RoundDownToMultiple(992U, 16U) == 992, kName, "992 is a multiple of 16");
  Check(RoundDownToMultiple(15U, 16U) == 0, kName, "15 rounds down to 0");
}

}  // namespace

int main() {
  TestDivide();
  TestMultiple();
  TestDown();
  return prvsly::test::Finish();
}
