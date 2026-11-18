//
// disk_actions_test.cpp
//
// Tests what Insert Disk... and New Blank Disk... do with the card
// (interface/f12/disks/disk_actions.hpp): the image the browser chose put
// into the drive the Disks panel shows, a browser with none chosen, a blank
// floppy made and put into the floppy drive with its progress told, and a
// card that takes only part of a blank disk or makes none, each leaving the
// drives as they were and telling the log.
//
//   make -f scripts/build/host_tests.mk test
//
// The board's calls, the card's root and paths on it and the log, are stood
// in for here. The card is a folder of the test's own, which it removes again.
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/memory/span_at.hpp"
#include "core/next/next_blanks.hpp"
#include "core/next/next_browser.hpp"
#include "core/next/next_choices.hpp"
#include "core/next/next_folder.hpp"
#include "core/testing/check.hpp"
#include "emulator/previous/machine/blank_disks.hpp"
#include "emulator/previous/machine/next_machine.h"
#include "emulator/previous/machine/next_settings.hpp"
#include "host/log.h"
#include "interface/f12/disks/disk_actions.hpp"
#include "interface/f12/menu_settings.hpp"
#include "interface/f12/menu_values.hpp"

#include <signal.h>
#include <sys/resource.h>
#include <unistd.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {

namespace machine = prvsly::machine;
namespace next = prvsly::next;
using prvsly::f12::MenuValues;
using prvsly::f12::Setting;
using prvsly::test::Check;

/// The image the browser chooses in the card's disks folder: a hard disk's.
constexpr std::string_view kImage = "nextstep.dd";
/// The floppy the test makes: the first of `next::kFloppyBlanks`, 720 KB, the
/// smallest blank there is.
constexpr std::size_t kSmallestFloppy = 0;
/// The largest file the card takes when it is "full": `100000` bytes, short
/// of a 720 KB floppy.
constexpr rlim_t kFullCard = 100000;

/** @brief What the board's calls answer, and what they were told. */
struct Board {
  std::string root;                 ///< The card's root, a folder of the test's own; empty until `MakeCard()`.
  std::vector<std::string> logged;  ///< The log's lines; none at the start.
};

/// The board the actions talk to.
Board s_Board;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): what the stand-ins below answer

}  // namespace

extern "C" {

const char *prvsly_next_card_root() { return s_Board.root.c_str(); }

void prvsly_next_card_path(char *path, unsigned size, const char *folder, const char *name) {
  std::filesystem::path joined{s_Board.root};
  if (*folder != '\0') {
    joined /= folder;
  }
  joined /= name;
  const std::string text = joined.string();
  const std::span<char> out{path, size};
  if (text.size() >= out.size()) {
    if (!out.empty()) {
      out.front() = '\0';
    }
    return;
  }
  std::ranges::copy(text, out.begin());
  prvsly::At(out, text.size()) = '\0';
}

void prvsly_log(const char *message) { s_Board.logged.emplace_back(message); }

}  // extern "C"

namespace {

/**
 * @brief Reads the test's card as the browser asks: the root holds the disks
 *        folder, and that folder `kImage`.
 * @param folder The folder from the card's root.
 * @param out Where its rows go.
 * @return `true` for the root and the disks folder; `false` for any other.
 */
bool ReadTestCard(std::string_view folder, next::CardFolder &out) {
  out.Clear();
  if (folder.empty()) {
    return out.Add(next::kDisksFolder, true);
  }
  if (folder == next::kDisksFolder) {
    return out.Add(kImage, false);
  }
  return false;
}

/** @brief Keeps each percent a disk being written tells, as `machine::BlankProgress`. */
void Record(void *context, std::string_view /*file*/, int percent) { static_cast<std::vector<int> *>(context)->push_back(percent); }

/**
 * @brief Makes the card: an empty folder, its root.
 * @return `true` once it is there.
 */
bool MakeCard() {
  std::string pattern = (std::filesystem::temp_directory_path() / "prvsly-disk-actions-XXXXXX").string();
  if (mkdtemp(pattern.data()) == nullptr) {
    return false;
  }
  s_Board.root = pattern;
  return true;
}

/**
 * @brief Whether the log holds a line with some text.
 * @param text What the line holds.
 * @return `true` if one does.
 */
bool Logged(std::string_view text) {
  return std::ranges::any_of(s_Board.logged, [text](const std::string &line) { return line.find(text) != std::string::npos; });
}

/**
 * @brief Values as the menu opens on the NeXT's defaults, with a drive chosen.
 * @param drive The drive's row in the Disks panel's list.
 * @param drives The drives, which the group shows.
 * @return The values.
 */
MenuValues WithDrive(std::size_t drive, machine::Drives &drives) {
  MenuValues values;
  prvsly::f12::ShowNextSettings(machine::NextSettings{}, values);
  values.SetChoice(Setting::Drive, static_cast<int>(drive));
  prvsly::f12::FollowDriveChange(Setting::Drive, values, drives);
  return values;
}

void TestTheChosenImageGoesIntoTheDrive() {
  const char *name = "insert";
  s_Board.logged.clear();
  next::CardBrowser browser{ReadTestCard};
  browser.Open();
  Check(browser.Choose(1, 0) && browser.ImageChosen(), name, "the browser chooses the image in the disks folder");
  machine::Drives drives{};
  MenuValues values = WithDrive(0, drives);
  prvsly::f12::InsertChosenDisk(browser, values, drives);
  const std::string expected = (std::filesystem::path{s_Board.root} / next::kDisksFolder / kImage).string();
  Check(drives[0].inserted && drives[0].image.View() == expected && drives[0].device == next::ScsiDevice::HardDisk, name,
        "the image is in the first SCSI target, by its path on the card, a hard disk");
  Check(values.DiskInDrive() && s_Board.logged.empty(), name, "the group shows it, and the log hears nothing");
}

void TestNoImageChosenChangesNothing() {
  const char *name = "insert none";
  s_Board.logged.clear();
  next::CardBrowser browser{ReadTestCard};
  browser.Open();
  machine::Drives drives{};
  MenuValues values = WithDrive(0, drives);
  const machine::Drives before = drives;
  prvsly::f12::InsertChosenDisk(browser, values, drives);
  Check(drives == before && Logged("could not be put into the drive"), name, "the drives stay, and the log hears of it");
}

void TestABlankFloppyIsMadeAndGoesIntoTheFloppyDrive() {
  const char *name = "create";
  s_Board.logged.clear();
  machine::Drives drives{};
  MenuValues values = WithDrive(next::kFirstFloppyDrive, drives);
  std::vector<int> told;
  const next::BlankDisk &floppy = prvsly::At(std::span{next::kFloppyBlanks}, kSmallestFloppy);
  prvsly::f12::CreateBlankDisk(floppy, values, drives, Record, &told);
  const std::filesystem::path made = std::filesystem::path{s_Board.root} / next::kDisksFolder / floppy.file;
  const machine::DriveSettings &held = prvsly::At(std::span{drives}, next::kFirstFloppyDrive);
  Check(std::filesystem::file_size(made) == floppy.bytes && held.inserted && held.connected && held.image.View() == made.string(),
        name, "the floppy is written to the disks folder and is in the floppy drive");
  Check(!told.empty() && told.back() == machine::kBlankDone && s_Board.logged.empty(), name,
        "its progress is told to the end, and the log hears nothing");
}

void TestACardThatTakesPartOfTheDiskLeavesTheDrives() {
  const char *name = "full card";
  s_Board.logged.clear();
  machine::Drives drives{};
  MenuValues values = WithDrive(next::kFirstFloppyDrive, drives);
  const machine::Drives before = drives;
  struct rlimit original {};
  getrlimit(RLIMIT_FSIZE, &original);
  signal(SIGXFSZ, SIG_IGN);
  const struct rlimit full {.rlim_cur = kFullCard, .rlim_max = original.rlim_max};
  setrlimit(RLIMIT_FSIZE, &full);
  prvsly::f12::CreateBlankDisk(prvsly::At(std::span{next::kFloppyBlanks}, kSmallestFloppy), values, drives);
  setrlimit(RLIMIT_FSIZE, &original);
  Check(drives == before && Logged("was not written: the card may be full"), name,
        "the drives stay, and the log hears that the card may be full");
}

void TestACardWithoutADisksFolderMakesNone() {
  const char *name = "not created";
  s_Board.logged.clear();
  const std::string card = s_Board.root;
  // A file where the card's root should be: no disks folder can be made in it.
  s_Board.root = (std::filesystem::path{card} / "not-a-folder").string();
  std::ofstream{s_Board.root} << "x";
  machine::Drives drives{};
  MenuValues values = WithDrive(next::kFirstFloppyDrive, drives);
  const machine::Drives before = drives;
  prvsly::f12::CreateBlankDisk(prvsly::At(std::span{next::kFloppyBlanks}, kSmallestFloppy), values, drives);
  s_Board.root = card;
  Check(drives == before && Logged("could not be made on the card"), name, "the drives stay, and the log hears of it");
}

}  // namespace

int main() {
  if (!MakeCard()) {
    Check(false, "disk actions", "the test's card is made");
    return prvsly::test::Finish();
  }
  TestTheChosenImageGoesIntoTheDrive();
  TestNoImageChosenChangesNothing();
  TestABlankFloppyIsMadeAndGoesIntoTheFloppyDrive();
  TestACardThatTakesPartOfTheDiskLeavesTheDrives();
  TestACardWithoutADisksFolderMakesNone();
  std::error_code ignored;
  std::filesystem::remove_all(s_Board.root, ignored);
  return prvsly::test::Finish();
}
