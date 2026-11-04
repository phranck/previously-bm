//
// start_disk_test.cpp
//
// Tests whether a drive holds the disk the NeXT is set to start from
// (emulator/previous/machine/start_disk.hpp): a disk in a SCSI target of any
// kind, or in a connected optical or floppy drive; none in an empty drive, in
// a target of no kind or in a drive not connected; each start device asking
// only its own drives; and the ROM monitor and the network asking none.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "emulator/previous/machine/start_disk.hpp"

#include "core/memory/span_at.hpp"
#include "core/testing/check.hpp"

#include <cstddef>
#include <span>

namespace {

namespace machine = prvsly::machine;
namespace next = prvsly::next;
using machine::DriveSettings;
using machine::Drives;
using machine::MissingStartDisk;
using prvsly::test::Check;

constexpr const char *kName = "start disk";
/// A SCSI target past the first, so the rule asks more than target `0`.
constexpr std::size_t kLaterTarget = 4;
/// The second optical drive, so the rule asks more than the first.
constexpr std::size_t kSecondOptical = next::kFirstOpticalDrive + 1;

/**
 * @brief The drives with one of them set.
 * @param place The drive's place in the Disks panel's list.
 * @param drive What it holds.
 * @return Every other drive empty, of no kind and not connected.
 */
Drives With(std::size_t place, const DriveSettings &drive) {
  Drives drives{};
  prvsly::At(std::span{drives}, place) = drive;
  return drives;
}

void TestDrive() {
  Check(machine::HoldsDisk({.device = next::ScsiDevice::HardDisk, .inserted = true}) &&
            machine::HoldsDisk({.device = next::ScsiDevice::CdRom, .inserted = true}) &&
            machine::HoldsDisk({.connected = true, .inserted = true}),
        kName, "a disk in a SCSI target of any kind, or in a connected drive, is held");
  Check(!machine::HoldsDisk({.device = next::ScsiDevice::CdRom}) && !machine::HoldsDisk({.connected = true}) &&
            !machine::HoldsDisk({.inserted = true}),
        kName, "an empty drive holds none, and a disk in a drive the NeXT doesn't see is none either");
}

void TestScsi() {
  Check(MissingStartDisk(next::BootDevice::ScsiDisk, Drives{}) == PRVSLY_START_DISK_SCSI, kName,
        "SCSI Disk without a disk in any target is missing");
  Check(!MissingStartDisk(next::BootDevice::ScsiDisk,
                          With(kLaterTarget, {.device = next::ScsiDevice::HardDisk, .inserted = true})),
        kName, "a hard disk in a later target is enough");
  Check(MissingStartDisk(next::BootDevice::ScsiDisk, With(0, {.device = next::ScsiDevice::CdRom})) == PRVSLY_START_DISK_SCSI,
        kName, "an empty CD-ROM drive holds none");
  Check(MissingStartDisk(next::BootDevice::ScsiDisk, With(next::kFirstOpticalDrive, {.connected = true, .inserted = true})) ==
            PRVSLY_START_DISK_SCSI,
        kName, "an optical disk is no SCSI disk");
}

void TestOptical() {
  Check(MissingStartDisk(next::BootDevice::OpticalDisk, Drives{}) == PRVSLY_START_DISK_OPTICAL, kName,
        "Optical Disk without a disk in either drive is missing");
  Check(!MissingStartDisk(next::BootDevice::OpticalDisk, With(kSecondOptical, {.connected = true, .inserted = true})),
        kName, "a disk in the second optical drive is enough");
  Check(MissingStartDisk(next::BootDevice::OpticalDisk, With(next::kFirstOpticalDrive, {.inserted = true})) ==
            PRVSLY_START_DISK_OPTICAL,
        kName, "a disk in a drive not connected is none");
  Check(MissingStartDisk(next::BootDevice::OpticalDisk, With(0, {.device = next::ScsiDevice::HardDisk, .inserted = true})) ==
            PRVSLY_START_DISK_OPTICAL,
        kName, "a hard disk is no optical disk");
}

void TestFloppy() {
  Check(MissingStartDisk(next::BootDevice::FloppyDisk, With(next::kFirstFloppyDrive, {.connected = true})) ==
            PRVSLY_START_DISK_FLOPPY,
        kName, "Floppy Disk with an empty floppy drive is missing");
  Check(!MissingStartDisk(next::BootDevice::FloppyDisk, With(next::kFirstFloppyDrive, {.connected = true, .inserted = true})),
        kName, "a floppy in the connected drive is enough");
  Check(MissingStartDisk(next::BootDevice::FloppyDisk, With(kSecondOptical, {.connected = true, .inserted = true})) ==
            PRVSLY_START_DISK_FLOPPY,
        kName, "an optical disk is no floppy");
}

void TestNoDisk() {
  Check(!MissingStartDisk(next::BootDevice::RomMonitor, Drives{}) && !MissingStartDisk(next::BootDevice::Network, Drives{}),
        kName, "the ROM monitor and the network need no disk");
}

void TestStartWatch() {
  machine::StartWatch watch;
  Check(!watch.Unlooked(0), kName, "before the first start there is nothing to look for");
  Check(watch.Unlooked(1), kName, "a start makes the disk to be looked for");
  watch.Looked(1);
  Check(!watch.Unlooked(1), kName, "once looked for, the same start asks nothing");
  Check(watch.Unlooked(2), kName, "a restart while the NeXT runs asks again");
}

}  // namespace

int main() {
  TestDrive();
  TestScsi();
  TestOptical();
  TestFloppy();
  TestNoDisk();
  TestStartWatch();
  return prvsly::test::Finish();
}
