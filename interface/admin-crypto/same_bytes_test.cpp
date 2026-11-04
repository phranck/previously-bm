//
// same_bytes_test.cpp
//
// Tests the comparison of two secrets (interface/admin-crypto/same_bytes.hpp):
// equal bytes are the same, and any difference, in length or in a single bit
// at any place, is not.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/admin-crypto/same_bytes.hpp"
#include "core/testing/check.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace {

using prvsly::crypto::SameBytes;
using prvsly::test::Check;

constexpr const char *kName = "same bytes";

void TestSame() {
  const std::array<std::uint8_t, 4> one{1, 2, 3, 4};
  const std::array<std::uint8_t, 4> copy{1, 2, 3, 4};
  Check(SameBytes(one, copy) && SameBytes(std::span<const std::uint8_t>{}, std::span<const std::uint8_t>{}), kName,
        "equal bytes are the same, also none");
}

void TestDifferent() {
  const std::array<std::uint8_t, 4> one{1, 2, 3, 4};
  bool every_place = true;
  for (std::size_t place = 0; place < one.size(); ++place) {
    std::array<std::uint8_t, 4> other = one;
    other.at(place) ^= 0x80U;
    every_place = every_place && !SameBytes(one, other);
  }
  Check(every_place, kName, "one bit that differs, at any place, is found");
  const std::array<std::uint8_t, 3> shorter{1, 2, 3};
  Check(!SameBytes(one, shorter) && !SameBytes(shorter, one) && !SameBytes(one, std::span<const std::uint8_t>{}), kName,
        "a prefix is not the same, nor is nothing");
}

}  // namespace

int main() {
  TestSame();
  TestDifferent();
  return prvsly::test::Finish();
}
