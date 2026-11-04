//
// next_choices_test.cpp
//
// Tests the choices a NeXT's settings offer (core/next/next_choices.hpp):
// the machine Previous's settings describe, the memory each machine takes
// and how it lies in the banks as Previous's own dialog lays it out, the
// mouse's speed nearest a scale, and the device the NeXT starts from.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/next/next_choices.hpp"

#include "core/testing/check.hpp"

#include <cstddef>

namespace {

namespace next = prvsly::next;
using prvsly::test::Check;

constexpr const char *kName = "next choices";
/// The machines' places in `next::kMachines`.
constexpr std::size_t kCube = 1;
constexpr std::size_t kCubeTurbo = 2;      ///< As `kCube`.
constexpr std::size_t kStation = 3;        ///< As `kCube`.
constexpr std::size_t kStationColor = 5;   ///< As `kCube`.

void TestMachines() {
  Check(next::MachineOf(next::Model::Cube030, false, false) == 0 &&
            next::MachineOf(next::Model::Station, true, true) == next::kMachines.size() - 1 &&
            next::MachineOf(next::Model::Cube040, true, false) == kCubeTurbo,
        kName, "each machine Previous describes is one of the seven");
  Check(!next::MachineOf(next::Model::Cube040, false, true) && !next::MachineOf(next::Model::Cube030, true, false), kName,
        "a Color cube and a Turbo NeXT Computer are none");
}

void TestMemory() {
  Check(next::MemoryOf(next::kMachines[kCubeTurbo]).size() == 5 && next::MemoryOf(next::kMachines[kCube]).size() == 4 &&
            next::MemoryOf(next::kMachines[kStation]).size() == 3 && next::MemoryOf(next::kMachines[kStationColor]).size() == 3,
        kName, "a Turbo takes up to 128 MB, a cube 64, a NeXTstation and a Color 32");
  bool adds_up = true;
  for (const next::Machine &machine : next::kMachines) {
    const auto sizes = next::MemoryOf(machine);
    for (std::size_t size = 0; size < sizes.size(); ++size) {
      int sum = 0;
      for (const int bank : sizes[size]) {
        sum += bank;
      }
      adds_up = adds_up && sum == next::kMemorySizes[size].megabytes;
    }
  }
  Check(adds_up, kName, "every machine's banks add up to the size they stand for");
  Check(next::MemoryOf(next::kMachines[kStationColor])[2] == next::Banks{8, 8, 8, 8} &&
            next::MemoryOf(next::kMachines[kStation])[2] == next::Banks{16, 16, 0, 0},
        kName, "a Color's 32 MB lie in four banks of 8, a NeXTstation's in two of 16, as Previous's dialog has them");
  Check(next::MemorySizeOf(next::kMachines[kCube], {16, 16, 16, 16}) == 3 &&
            !next::MemorySizeOf(next::kMachines[kStation], {16, 16, 16, 16}) &&
            !next::MemorySizeOf(next::kMachines[kCube], {8, 8, 8, 8}),
        kName, "banks are a size only on a machine that lays it out so");
}

void TestMouseAndStart() {
  Check(next::MouseSpeedOf(1.0F) == 2 && next::MouseSpeedOf(0.6F) == 0 && next::MouseSpeedOf(1.8F) == 4 && next::MouseSpeedOf(9.0F) == 4,
        kName, "the mouse's speed nearest a scale");
  Check(next::StartDeviceOf(next::BootDevice::RomMonitor) == 0 && next::StartDeviceOf(next::BootDevice::Network) == 4 &&
            next::StartDeviceOf(next::BootDevice::OpticalDisk) == 2,
        kName, "each device in the menu's order, the network last");
  Check(next::ScsiKindOf(next::ScsiDevice::HardDisk) == 0 && next::ScsiKindOf(next::ScsiDevice::CdRom) == 1 &&
            next::ScsiKindOf(next::ScsiDevice::Floppy) == 2 && next::ScsiKindOf(next::ScsiDevice::None) == 3,
        kName, "each SCSI device its kind, none last");
  Check(next::kDrives == 10, kName, "seven SCSI targets, two optical drives and a floppy drive");
}

}  // namespace

int main() {
  TestMachines();
  TestMemory();
  TestMouseAndStart();
  return prvsly::test::Finish();
}
