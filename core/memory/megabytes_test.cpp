/**
 * @file megabytes_test.cpp
 * @brief Tests the counting of memory in megabytes (`megabytes.hpp`): whole megabytes, a part of one, and a count too large for the result.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/memory/megabytes.hpp"
#include "core/testing/check.hpp"

#include <cstdint>
#include <limits>

namespace {

using prvsly::kBytesPerMegabyte;
using prvsly::WholeMegabytes;
using prvsly::test::Check;

constexpr const char *kName = "megabytes";
constexpr std::uint64_t kNeXTRamMegabytes = 64;  ///< A NeXT's RAM as Previous allocates it for a cube, in megabytes.

void TestWholeMegabytesAreCounted() {
  Check(WholeMegabytes(kNeXTRamMegabytes * kBytesPerMegabyte) == kNeXTRamMegabytes, kName, "64 MB of bytes are 64 megabytes");
  Check(WholeMegabytes(0) == 0, kName, "no bytes are no megabytes");
}

void TestAPartOfAMegabyteIsLeftOut() {
  Check(WholeMegabytes(kNeXTRamMegabytes * kBytesPerMegabyte - 1) == kNeXTRamMegabytes - 1, kName, "a megabyte less one byte counts one megabyte less");
  Check(WholeMegabytes(kBytesPerMegabyte - 1) == 0, kName, "less than a megabyte is none");
}

void TestTooManyMegabytesAreTheMostThereCanBe() {
  Check(WholeMegabytes(std::numeric_limits<std::uint64_t>::max()) == std::numeric_limits<std::uint32_t>::max(), kName,
        "more megabytes than the result holds read as the most it holds");
}

}  // namespace

int main() {
  TestWholeMegabytesAreCounted();
  TestAPartOfAMegabyteIsLeftOut();
  TestTooManyMegabytesAreTheMostThereCanBe();
  return prvsly::test::Finish();
}
