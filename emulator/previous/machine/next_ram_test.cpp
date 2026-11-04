/**
 * @file next_ram_test.cpp
 * @brief Tests what the emulator tells of the NeXT's RAM (`next_ram.cpp`): none before Previous allocates it, its size in megabytes once it has, and none again once it is freed.
 *
 *   make -f scripts/build/host_tests.mk test
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/memory/megabytes.hpp"
#include "core/testing/check.hpp"
#include "emulator/previous/host/prefix.h"
#include "emulator/previous/machine/next_machine.h"

#include <cstdint>

namespace {

using prvsly::kBytesPerMegabyte;
using prvsly::test::Check;

constexpr const char *kName = "NeXT RAM";
constexpr std::uint32_t kCubeRamMegabytes = 64;    ///< What Previous allocates for a cube's RAM, in megabytes (`NEXT_RAM_ALLOC` in its `cpu/memory.c`).
constexpr std::uint32_t kTurboRamMegabytes = 128;  ///< What it allocates for a Turbo's (`NEXT_RAM_ALLOC_T`).

/** @brief Previous allocates a NeXT's RAM. @param megabytes Its size in megabytes. */
void Allocate(std::uint32_t megabytes) { prvsly_next_ram_allocated(static_cast<std::uint32_t>(megabytes * kBytesPerMegabyte)); }

void TestNoRamBeforePreviousAllocatesIt() {
  Check(prvsly_next_ram_megabytes() == 0, kName, "before Previous allocates the NeXT's RAM the emulator holds none");
}

void TestTheRamIsItsSizeInMegabytes() {
  Allocate(kCubeRamMegabytes);
  Check(prvsly_next_ram_megabytes() == kCubeRamMegabytes, kName, "a cube's RAM is the 64 MB Previous allocated");
  Allocate(kTurboRamMegabytes);
  Check(prvsly_next_ram_megabytes() == kTurboRamMegabytes, kName, "a machine changed to a Turbo holds the Turbo's 128 MB");
}

void TestFreedRamIsNone() {
  Allocate(kCubeRamMegabytes);
  prvsly_next_ram_allocated(0);
  Check(prvsly_next_ram_megabytes() == 0, kName, "RAM Previous freed is held no more");
}

}  // namespace

int main() {
  TestNoRamBeforePreviousAllocatesIt();
  TestTheRamIsItsSizeInMegabytes();
  TestFreedRamIsNone();
  return prvsly::test::Finish();
}
