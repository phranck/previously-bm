//
// next_choices_test.cpp
//
// Tests the choices a NeXT's settings offer (core/next/next_choices.hpp):
// the machine Previous's settings describe, the models each board comes in
// and the processor and clock each machine has, the memory each machine takes
// and how it lies in the banks as Previous's own dialog lays it out, the
// mouse's speed nearest a scale, the device the NeXT starts from, and the
// CPU clock's steps with those a Pi's ARM keeps up with.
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

void TestModelsAndVariants() {
  Check(next::VariantsOf(next::Model::Cube030) == 1 && next::VariantsOf(next::Model::Cube040) == 2 &&
            next::VariantsOf(next::Model::Station) == next::kVariants.size(),
        kName, "the NeXT Computer comes in one model, the NeXTcube in Standard and Turbo, the NeXTstation in all four");
  bool every = true;
  for (std::size_t machine = 0; machine < next::kMachines.size(); ++machine) {
    const next::Machine &each = next::kMachines[machine];
    every = every && next::MachineOf(each.model, next::VariantOf(each)) == machine &&
            next::VariantOf(each) < next::VariantsOf(each.model) && next::kModels[next::ModelPlaceOf(each.model)] == each.model;
  }
  Check(every, kName, "each of the seven machines is a board in one of the models it comes in, and back");
  Check(!next::MachineOf(next::Model::Cube040, 2) && !next::MachineOf(next::Model::Station, next::kVariants.size()), kName,
        "a model the board doesn't come in, and one past the models, is no machine");
  Check(next::MachineFor(next::Model::Cube040, 1) == kCubeTurbo && next::MachineFor(next::Model::Cube040, 3) == kCube &&
            next::MachineFor(next::Model::Station, 2) == kStationColor && next::MachineFor(next::Model::Cube030, 1) == 0,
        kName, "a board chosen while a model is takes it where it comes in it, and is its Standard where not");
  Check(next::ModelNameOf(next::Model::Cube030) == "NeXT Computer" && next::ModelNameOf(next::Model::Cube040) == "NeXTcube" &&
            next::ModelNameOf(next::Model::Station) == "NeXTstation",
        kName, "each board is called by the name of its Standard model");
  Check(next::ProcessorOf(next::Model::Cube030) == "68030" && next::ProcessorOf(next::Model::Station) == "68040" &&
            next::MegahertzOf(next::kMachines[kCube]) == 25 && next::MegahertzOf(next::kMachines[kCubeTurbo]) == 33,
        kName, "the NeXT Computer has a 68030, the others a 68040, at 25 MHz and 33 MHz for a Turbo");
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

void TestCpuClocks() {
  Check(next::MegahertzAt(next::kMachines[kCube], next::kOriginalCpuClock) == 25 &&
            next::MegahertzAt(next::kMachines[kCubeTurbo], next::kOriginalCpuClock) == 33 &&
            next::MegahertzAt(next::kMachines[kCube], next::kCpuClocks.size()) == 25,
        kName, "Original, and a place past the steps, is the machine's own clock");
  bool every = true;
  for (const next::Machine &machine : next::kMachines) {
    for (std::size_t clock = 1; clock < next::kCpuClocks.size(); ++clock) {
      every = every && next::MegahertzAt(machine, clock) == next::kCpuClocks[clock].megahertz &&
              next::CpuClockOf(machine, next::kCpuClocks[clock].megahertz) == clock;
    }
    every = every && next::CpuClockOf(machine, next::MegahertzOf(machine)) == next::kOriginalCpuClock;
  }
  Check(every, kName, "each step is its clock on every machine and back, the machine's own clock Original");
  Check(!next::CpuClockOf(next::kMachines[kCube], 33) && !next::CpuClockOf(next::kMachines[kCubeTurbo], 25) &&
            !next::CpuClockOf(next::kMachines[kCube], 20),
        kName, "a clock that is neither the machine's own nor a step is none");
  Check(next::IsCpuClockStep(80) && next::IsCpuClockStep(40) && !next::IsCpuClockStep(33) && !next::IsCpuClockStep(0), kName,
        "only the steps above Original are steps");
  Check(next::CpuClocksFor(2400) == next::kCpuClocks.size() && next::CpuClocksFor(1800) == 2 && next::CpuClocksFor(1500) == 1 &&
            next::CpuClocksFor(0) == 1,
        kName, "a Pi 5 keeps up with every step, a Pi 4 at 1800 MHz with 40 MHz, one at 1500 MHz with Original alone");
}

}  // namespace

int main() {
  TestMachines();
  TestModelsAndVariants();
  TestMemory();
  TestMouseAndStart();
  TestCpuClocks();
  return prvsly::test::Finish();
}
