//
// bus_test.cpp
//
// Tests the NeXTbus slot of an address (emulator/previous/bus/bus_slot.hpp):
// the CPU board's slot 0, a Cube's slots, and the bits around them left out.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/testing/check.hpp"
#include "emulator/previous/bus/bus_slot.hpp"

namespace {

using prvsly::NextBusSlot;
using prvsly::test::Check;

void TestSlots() {
  const char *name = "slots";
  Check(NextBusSlot(0x00000000U) == prvsly::kCpuSlot && NextBusSlot(0x00FFFFFFU) == prvsly::kCpuSlot, name,
        "slot 0, the CPU board's, under 0x01000000");
  Check(NextBusSlot(0x02000000U) == 2 && NextBusSlot(0x0F123456U) == 15, name, "bits 24 to 27 name the slot");
  Check(NextBusSlot(0xF2000000U) == 2, name, "the bits above them don't");
}

}  // namespace

int main() {
  TestSlots();
  return prvsly::test::Finish();
}
