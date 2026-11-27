//
// card_folders_test.cpp
//
// Tests reading the card's folders as Insert Disk... browses them
// (emulator/previous/machine/card_folders.hpp) on a card the test makes in
// a folder of its own and removes again: the folders and disk images
// listed, folders first, hidden names and other files left out, a folder
// in a folder, and a folder that isn't there; and the ROMs Choose ROM...
// lists for a machine, those that start it, each with the machines it
// starts.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/next/next_choices.hpp"
#include "core/testing/check.hpp"
#include "emulator/previous/machine/card_folders.hpp"
#include "emulator/previous/machine/next_machine.h"

#include <unistd.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <string_view>

namespace {

using prvsly::test::Check;

constexpr const char *kName = "card folders";

/// The card the test makes: its root, a folder in the system's temporary
/// folder; empty until `MakeCard()`.
std::string s_Root;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one card, read by prvsly_next_card_root()

/**
 * @brief Makes the card: a disks folder with images, a hidden one and a
 *        note, a folder in it, and a roms folder.
 * @return `true` once it is there.
 */
bool MakeCard() {
  std::string pattern = (std::filesystem::temp_directory_path() / "prvsly-card-folders-XXXXXX").string();
  if (mkdtemp(pattern.data()) == nullptr) {
    return false;
  }
  s_Root = pattern;
  const std::filesystem::path root{s_Root};
  std::filesystem::create_directories(root / "disks" / "nextstep");
  std::filesystem::create_directories(root / "disks" / "folder.dd");
  std::filesystem::create_directories(root / "roms");
  for (const char *file : {"previously-pi4.img", "disks/nextstep-3.3.dd", "disks/Developer.ISO", "disks/.hidden.dd", "disks/notes.txt",
                           "disks/nextstep/nextstep-3.0.img", "roms/Rev_2.5_v66.BIN"}) {
    std::ofstream{root / file} << "x";
  }
  return true;
}

void TestRead() {
  prvsly::next::CardFolder folder;
  Check(prvsly::machine::ReadCardFolder("disks", folder), kName, "a folder is read");
  constexpr std::array<std::string_view, 4> kDisks{"folder.dd", "nextstep", "Developer.ISO", "nextstep-3.3.dd"};
  constexpr std::array<bool, 4> kDisksFolders{true, true, false, false};
  Check(std::ranges::equal(folder.Names(), kDisks) && std::ranges::equal(folder.Folders(), kDisksFolders), kName,
        "its folders, then its disk images, a folder named like an image a folder, hidden names and other files left out");
  Check(prvsly::machine::ReadCardFolder("disks/nextstep", folder) && folder.Names().size() == 1 &&
            folder.Names()[0] == "nextstep-3.0.img",
        kName, "a folder in a folder");
  Check(prvsly::machine::ReadCardFolder("", folder) && folder.Names().size() == 2 && folder.Names()[0] == "disks" &&
            !folder.Find("previously-pi4.img") &&
            prvsly::machine::ReadCardFolder("roms", folder) && folder.Names().empty(),
        kName, "the root, which lists folders alone and not its kernel, and a folder of ROMs, which are no disk images");
  Check(!prvsly::machine::ReadCardFolder("gone", folder) && folder.Names().empty(), kName,
        "a folder that isn't there is not read, and lists nothing");
  Check(!prvsly::machine::ReadCardFolder(std::string(FILENAME_MAX, 'a'), folder) && folder.Names().empty(), kName,
        "a folder whose path doesn't fit is not read");
}

/**
 * @brief Writes a file of zeros on the card.
 * @param name Its path from the card's root.
 * @param bytes Its size.
 */
void WriteZeros(const std::filesystem::path &name, std::size_t bytes) {
  std::ofstream file{std::filesystem::path{s_Root} / name, std::ios::binary};
  const std::string zeros(bytes, '\0');
  file.write(zeros.data(), static_cast<std::streamsize>(zeros.size()));
}

void TestRoms() {
  constexpr std::size_t kSmallRomBytes = std::size_t{64} * 1024U;
  constexpr std::size_t kLargeRomBytes = std::size_t{128} * 1024U;
  WriteZeros("roms/Rev_3.3_v74.BIN", kLargeRomBytes);
  WriteZeros("roms/Rev_1.0_v41.BIN", kSmallRomBytes);
  WriteZeros("roms/ND_step1_v43.BIN", kLargeRomBytes);
  WriteZeros("roms/.hidden.bin", kSmallRomBytes);
  WriteZeros("roms/short.rom", kSmallRomBytes - 1);
  std::ofstream{std::filesystem::path{s_Root} / "roms" / "README.txt"} << "x";
  std::filesystem::create_directories(std::filesystem::path{s_Root} / "roms" / "old.bin");
  prvsly::next::CardFolder roms;
  constexpr std::array<std::string_view, 3> kRoms{"Rev_1.0_v41.BIN", "Rev_2.5_v66.BIN", "Rev_3.3_v74.BIN"};
  const auto machine = [](std::string_view name) -> const prvsly::next::Machine & {
    return *std::ranges::find(prvsly::next::kMachines, name, &prvsly::next::Machine::name);
  };
  // MakeCard()'s Rev_2.5_v66.BIN is one byte, which is no ROM's size.
  Check(prvsly::machine::ReadRomFolder("roms", machine("NeXTstation Color"), roms) && roms.Names().size() == 1 &&
            roms.Names()[0] == kRoms[2] && roms.Notes()[0] == "Turbos and Color",
        kName, "the ROMs of a ROM's size that start the machine, each with the machines its kind starts beside it; hidden names, "
               "other sizes, other files and folders left out");
  Check(prvsly::machine::ReadRomFolder("roms", machine("NeXT Computer"), roms) && roms.Names().size() == 1 && roms.Names()[0] == kRoms[0] &&
            roms.Notes()[0] == "NeXT Computer",
        kName, "the NeXT Computer's 64K ROM for the NeXT Computer alone");
  WriteZeros("roms/Rev_2.5_v66.BIN", kLargeRomBytes);
  Check(prvsly::machine::ReadRomFolder("roms", machine("NeXTstation Color"), roms) && std::ranges::equal(roms.Names(), std::span{kRoms}.subspan(1)) &&
            roms.Notes()[0] == "NeXTcube, NeXTstation, NeXTstation Color",
        kName, "the NeXTstation Color starts from both ROMs of 128K, sorted");
  Check(prvsly::machine::ReadRomFolder("roms", machine("NeXTcube"), roms) && roms.Names().size() == 1 && roms.Names()[0] == kRoms[1] &&
            prvsly::machine::ReadRomFolder("roms", machine("NeXTcube Turbo"), roms) && roms.Names().size() == 1 && roms.Names()[0] == kRoms[2],
        kName, "a NeXTcube from the ROM 2.x alone, a Turbo from the ROM 3.x alone");
  Check(prvsly::machine::ReadRomFolder("roms", machine("NeXTcube"), true, roms) && roms.Names().size() == 1 &&
            roms.Names()[0] == "ND_step1_v43.BIN" && roms.Notes()[0] == "NeXTdimension",
        kName, "the NeXTdimension's chooser lists its own 128K ROM alone");
  Check(!prvsly::machine::ReadRomFolder("gone", machine("NeXTcube"), roms) && roms.Names().empty(), kName,
        "a folder that isn't there lists no ROM");
}

void TestUnreadableRows() {
  const std::filesystem::path root{s_Root};
  std::filesystem::create_symlink(root / "gone.dd", root / "disks" / "broken.dd");
  prvsly::next::CardFolder folder;
  Check(prvsly::machine::ReadCardFolder("disks", folder) && !folder.Find("broken.dd"), kName,
        "an image that can't be looked at, a link to nothing, is left out");
  // A folder whose own path fits and a file whose path, with that folder's,
  // doesn't.
  constexpr std::size_t kLevels = 4;
  constexpr std::size_t kLevelBytes = 200;
  std::string deep;
  for (std::size_t level = 0; level < kLevels; ++level) {
    deep += (level == 0 ? "" : "/") + std::string(kLevelBytes, static_cast<char>('a' + level));
  }
  std::filesystem::create_directories(root / deep);
  std::ofstream{root / deep / (std::string(kLevelBytes, 'z') + ".dd")} << "x";
  Check(prvsly::machine::ReadCardFolder(deep, folder) && folder.Names().empty(), kName,
        "an image whose path doesn't fit is left out");
}

}  // namespace

extern "C" const char *prvsly_next_card_root() { return s_Root.c_str(); }

int main() {
  if (!MakeCard()) {
    Check(false, kName, "the test's card is made");
    return prvsly::test::Finish();
  }
  TestRead();
  TestRoms();
  TestUnreadableRows();
  std::error_code ignored;
  std::filesystem::remove_all(s_Root, ignored);
  return prvsly::test::Finish();
}
