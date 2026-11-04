//
// next_blanks_test.cpp
//
// Tests the blank disk images New Blank Disk... makes (core/next/next_blanks.hpp):
// the sizes and names of the hard disks and the floppies, that every file goes
// by the extension of a disk image of the right kind, that no two share a
// name, that each default is a row of its table, and which drive of the
// Disks panel takes which kind.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/next/next_blanks.hpp"

#include "core/memory/span_at.hpp"
#include "core/next/next_choices.hpp"
#include "core/next/next_images.hpp"
#include "core/testing/check.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace {

namespace next = prvsly::next;
using prvsly::test::Check;

constexpr const char *kName = "next blanks";
/// The size of a disk's block: `512` bytes, which every blank is a whole number of.
constexpr std::uint64_t kBlockBytes = 512;

/**
 * @brief Whether every blank of a table is made right.
 * @param blanks The table.
 * @param kind The kind of image each file must go by.
 * @return `true` if each has a name, a file of that kind and a size of whole
 *         blocks, the sizes grow from one to the next and the files differ.
 */
bool WellMade(std::span<const next::BlankDisk> blanks, next::ImageKind kind) {
  for (std::size_t at = 0; at < blanks.size(); ++at) {
    const next::BlankDisk &blank = prvsly::At(blanks, at);
    if (blank.name.empty() || next::ImageKindOf(blank.file) != kind || blank.bytes == 0 || blank.bytes % kBlockBytes != 0) {
      return false;
    }
    for (std::size_t other = 0; other < at; ++other) {
      const next::BlankDisk &earlier = prvsly::At(blanks, other);
      if (earlier.file == blank.file || earlier.bytes >= blank.bytes) {
        return false;
      }
    }
  }
  return true;
}

void TestTables() {
  Check(next::kHardDiskBlanks.size() == 9 && next::kFloppyBlanks.size() == 3, kName, "nine hard disks and three floppies");
  Check(WellMade(next::kHardDiskBlanks, next::ImageKind::HardDisk), kName,
        "each hard disk has a name, a hard disk image's file and a size of whole blocks, in growing order");
  Check(WellMade(next::kFloppyBlanks, next::ImageKind::FloppyDisk), kName, "so has each floppy, its file a floppy image's");
  Check(next::kHardDiskBlanks.front().bytes == 110100480ULL && next::kHardDiskBlanks.back().bytes == 2936012800ULL &&
            prvsly::At(std::span{next::kFloppyBlanks}, 1).bytes == 1474560ULL,
        kName, "the sizes are Previous's: 105 MB to 2.8 GB, and a 1.44 MB floppy");
  Check(next::kDefaultHardDiskBlank < next::kHardDiskBlanks.size() && prvsly::At(std::span{next::kHardDiskBlanks}, next::kDefaultHardDiskBlank).name == "660 MB" &&
            next::kDefaultFloppyBlank < next::kFloppyBlanks.size() && prvsly::At(std::span{next::kFloppyBlanks}, next::kDefaultFloppyBlank).name == "1.44 MB",
        kName, "the defaults are the 660 MB hard disk and the 1.44 MB floppy");
}

void TestKinds() {
  Check(next::BlanksOf(next::BlankKind::HardDisk).data() == next::kHardDiskBlanks.data() &&
            next::BlanksOf(next::BlankKind::Floppy).data() == next::kFloppyBlanks.data() &&
            next::DefaultBlankOf(next::BlankKind::HardDisk) == next::kDefaultHardDiskBlank &&
            next::DefaultBlankOf(next::BlankKind::Floppy) == next::kDefaultFloppyBlank,
        kName, "each kind gives its table and its default");
  Check(std::ranges::equal(next::BlankNamesOf(next::BlankKind::HardDisk), next::kHardDiskBlanks, {}, {}, &next::BlankDisk::name) &&
            std::ranges::equal(next::BlankNamesOf(next::BlankKind::Floppy), next::kFloppyBlanks, {}, {}, &next::BlankDisk::name),
        kName, "each kind's names are its disks' names, in order");
  const std::array hard_names = next::NamesOf(next::kHardDiskBlanks);
  const std::array floppy_names = next::NamesOf(next::kFloppyBlanks);
  Check(hard_names.size() == next::kHardDiskBlanks.size() && hard_names.front() == "105 MB" && hard_names.back() == "2.8 GB" &&
            floppy_names.size() == next::kFloppyBlanks.size() && floppy_names.front() == "720 KB",
        kName, "a table's names are its disks' names, in order");
  Check(next::BlankKindFor(0) == next::BlankKind::HardDisk && next::BlankKindFor(next::kScsiTargets - 1) == next::BlankKind::HardDisk, kName,
        "every SCSI target takes hard disks");
  Check(!next::BlankKindFor(next::kScsiTargets) && !next::BlankKindFor(next::kScsiTargets + next::kOpticalDrives - 1), kName,
        "an optical drive takes none, as its disks come formatted");
  Check(next::BlankKindFor(next::kScsiTargets + next::kOpticalDrives) == next::BlankKind::Floppy && !next::BlankKindFor(next::kDrives), kName,
        "the floppy drive takes floppies, and a row past the drives nothing");
}

}  // namespace

int main() {
  TestTables();
  TestKinds();
  return prvsly::test::Finish();
}
