//
// next_folder_test.cpp
//
// Tests a folder on the card as Insert Disk... lists it
// (core/next/next_folder.hpp): its rows added and found, the folders first
// and each group in the alphabet's order in any case, what stands beside a
// row kept with it, that a row past the most rows or the names' room is left
// out and the folder then says it is not complete, a path's file name, and
// which names are a ROM's.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/next/next_folder.hpp"

#include "core/testing/check.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>

namespace {

namespace next = prvsly::next;
using prvsly::test::Check;

constexpr const char *kName = "next folder";

void TestSorted() {
  next::CardFolder folder;
  Check(folder.Add("nextstep-3.3.img", false) && folder.Add("openstep", true) && folder.Add("Developer-3.3.iso", false) &&
            folder.Add("NeXTSTEP", true) && folder.Add("blank660.sd", false),
        kName, "rows are added");
  folder.Sort();
  constexpr std::array<std::string_view, 5> kSorted{"NeXTSTEP", "openstep", "blank660.sd", "Developer-3.3.iso", "nextstep-3.3.img"};
  constexpr std::array<bool, 5> kSortedFolders{true, true, false, false, false};
  Check(std::ranges::equal(folder.Names(), kSorted) && std::ranges::equal(folder.Folders(), kSortedFolders), kName,
        "the folders first, then the images, each in the alphabet's order in any case");
  Check(folder.Find("openstep") == 1 && folder.Find("blank660.sd") == 2 && !folder.Find("OPENSTEP"), kName,
        "a row is found by its name as the card writes it");
}

void TestNotes() {
  next::CardFolder folder;
  Check(folder.Add("Rev_3.3_v74.BIN", false, "Turbos and Color") && folder.Add("Rev_1.0_v41.BIN", false, "NeXT Computer") &&
            folder.Add("Rev_2.5_v66.BIN", false),
        kName, "rows are added with what stands beside them, or nothing");
  folder.Sort();
  constexpr std::array<std::string_view, 3> kNotes{"NeXT Computer", "", "Turbos and Color"};
  Check(folder.Names()[0] == "Rev_1.0_v41.BIN" && std::ranges::equal(folder.Notes(), kNotes), kName,
        "each row keeps what stands beside it through the sorting");
}

void TestSameInAnyCase() {
  next::CardFolder folder;
  static_cast<void>(folder.Add("disk.dd", false));
  static_cast<void>(folder.Add("Disk.dd", false));
  folder.Sort();
  Check(folder.Names().size() == 2 && folder.Names()[0] == "Disk.dd", kName,
        "two names the same in any case stand in the order of their bytes");
}

void TestFull() {
  next::CardFolder folder;
  Check(!folder.Add("", true) && folder.Names().empty() && folder.Complete(), kName, "an empty name is left out, and the folder is still complete");
  for (std::size_t row = 0; row < next::kFolderRows; ++row) {
    static_cast<void>(folder.Add(std::to_string(row), false));
  }
  Check(folder.Complete(), kName, "a folder of the most rows is complete");
  Check(folder.Names().size() == next::kFolderRows && !folder.Add("more.dd", false) && !folder.Complete(), kName,
        "a row past the most is left out, and the folder is no longer complete");
  folder.Clear();
  Check(folder.Complete(), kName, "a cleared folder is complete again");
  Check(folder.Names().empty() && folder.Add(std::string(next::kFolderNameBytes, 'a'), false) && !folder.Add("b", false) && !folder.Complete(), kName,
        "a name past the names' room is left out, the folder no longer complete, and a cleared folder holds nothing");
}

void TestFileName() {
  Check(next::FileNameOf("/previously/disks/nextstep-3.3.img") == "nextstep-3.3.img" && next::FileNameOf("name.dd") == "name.dd" &&
            next::FileNameOf("disks/").empty(),
        kName, "a path's file name is what follows its last separator, the whole of one without");
}

void TestRomName() {
  Check(next::IsRomName("Rev_3.3_v74.BIN") && next::IsRomName("x.Rom") && !next::IsRomName("bin") && !next::IsRomName("rom.txt") &&
            !next::IsRomName("README.txt"),
        kName, "a ROM's name ends in .bin or .rom, in any case");
  Check(next::IsDimensionRomName("ND_step1_v43.BIN") && next::IsDimensionRomName("nd_own.rom") && !next::IsDimensionRomName("Rev_2.5_v66.BIN") &&
            !next::IsDimensionRomName("ND") && !next::IsDimensionRomName("MyND_.BIN"),
        kName, "a NeXTdimension ROM's name starts ND_, in any case, and no other does");
}

}  // namespace

int main() {
  TestSorted();
  TestNotes();
  TestSameInAnyCase();
  TestFull();
  TestFileName();
  TestRomName();
  return prvsly::test::Finish();
}
