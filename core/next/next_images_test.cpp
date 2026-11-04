//
// next_images_test.cpp
//
// Tests the disk images a NeXT's drives take (core/next/next_images.hpp):
// each extension's kind in any case, a file's kind by its name, and that a
// ROM's `.bin` and a name without an extension are no disk image.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/next/next_images.hpp"

#include "core/testing/check.hpp"

#include <string>

namespace {

namespace next = prvsly::next;
using prvsly::test::Check;

constexpr const char *kName = "next images";

void TestExtensions() {
  Check(next::ImageKindOfExtension("dd") == next::ImageKind::HardDisk && next::ImageKindOfExtension("SD") == next::ImageKind::HardDisk &&
            next::ImageKindOfExtension("Iso") == next::ImageKind::CdRom &&
            next::ImageKindOfExtension("od") == next::ImageKind::OpticalDisk &&
            next::ImageKindOfExtension("fd") == next::ImageKind::FloppyDisk,
        kName, "each extension its kind, in any case");
  Check(!next::ImageKindOfExtension("bin") && !next::ImageKindOfExtension("") && !next::ImageKindOfExtension("d"), kName,
        "a ROM's extension, and none, are no disk image");
}

void TestNames() {
  Check(next::ImageKindOf("nextstep-3.3.dd") == next::ImageKind::HardDisk && next::ImageKindOf("blank660.sd") == next::ImageKind::HardDisk &&
            next::ImageKindOf("developer-3.3.ISO") == next::ImageKind::CdRom &&
            next::ImageKindOf("blank1440.fd") == next::ImageKind::FloppyDisk,
        kName, "a file's kind by what follows its last dot");
  Check(!next::ImageKindOf("Rev_2.5_v66.BIN") && !next::ImageKindOf("disks") && !next::ImageKindOf("nextstep.dd.txt") &&
            !next::ImageKindOf("image."),
        kName, "a ROM, a folder's name and another file are none");
}

void TestScsiDevices() {
  Check(next::ScsiDeviceFor(next::ImageKind::HardDisk) == next::ScsiDevice::HardDisk &&
            next::ScsiDeviceFor(next::ImageKind::CdRom) == next::ScsiDevice::CdRom &&
            next::ScsiDeviceFor(next::ImageKind::FloppyDisk) == next::ScsiDevice::Floppy &&
            next::ScsiDeviceFor(next::ImageKind::OpticalDisk) == next::ScsiDevice::HardDisk,
        kName, "a SCSI target takes the kind of the image, an optical disk's being read as a hard disk");
}

void TestImagePath() {
  next::ImagePath path;
  Check(path.View().empty() && path.FileName().empty(), kName, "a path is empty at the start");
  Check(path.Set("/sd/disks/nextstep/nextstep-3.3.img") && path.View() == "/sd/disks/nextstep/nextstep-3.3.img" &&
            path.FileName() == "nextstep-3.3.img",
        kName, "a path is set and gives its file name");
  next::ImagePath same;
  static_cast<void>(same.Set("/sd/disks/nextstep/nextstep-3.3.img"));
  Check(path == same, kName, "two paths of the same characters are the same");
  static_cast<void>(path.Set("/sd/a"));
  static_cast<void>(same.Set("/sd/a"));
  Check(path == same, kName, "and are so after a longer one was set first");
  Check(!path.Set(std::string(next::kCardPathBytes, 'a')) && path.View() == "/sd/a" && path.Set(std::string(next::kCardPathBytes - 1, 'a')),
        kName, "a path that doesn't fit is refused and the path stays, one that just fits is set");
  path.Clear();
  Check(path.View().empty() && path.FileName().empty(), kName, "a path is cleared");
  static_cast<void>(path.Set("name.dd"));
  Check(path.FileName() == "name.dd", kName, "a path without a folder is its own file name");
}

}  // namespace

int main() {
  TestExtensions();
  TestNames();
  TestScsiDevices();
  TestImagePath();
  return prvsly::test::Finish();
}
