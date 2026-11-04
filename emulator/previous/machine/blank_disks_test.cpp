//
// blank_disks_test.cpp
//
// Tests writing a blank disk image (emulator/previous/machine/blank_disks.hpp)
// on a card the test makes in a folder of its own and removes again: the
// disks folder made, the image written as zeros of the right size with its
// progress told, a name taken kept and the next free one used, every name
// taken, a path that doesn't fit, and a card that takes only part of it.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/memory/span_at.hpp"
#include "core/next/next_blanks.hpp"
#include "core/next/next_folder.hpp"
#include "core/testing/check.hpp"
#include "emulator/previous/machine/blank_disks.hpp"
#include "emulator/previous/machine/next_machine.h"

#include <signal.h>
#include <sys/resource.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {

namespace machine = prvsly::machine;
namespace next = prvsly::next;
using prvsly::test::Check;

constexpr const char *kName = "blank disks";

/// The floppy the test makes: the first of `next::kFloppyBlanks`, 720 KB, the
/// smallest blank there is.
constexpr std::size_t kSmallest = 0;
/// The room for a path: `next::kCardPathBytes`.
constexpr std::size_t kPathBytes = next::kCardPathBytes;
/// The room for a path too small for any: `8` bytes.
constexpr std::size_t kTooSmall = 8;
/// The largest file the card takes when it is "full": `100000` bytes, short
/// of a 720 KB floppy.
constexpr rlim_t kFullCard = 100000;

/// The card the test makes: its root, a folder in the system's temporary
/// folder; empty until `MakeCard()`.
std::string s_Root;  // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): the one card, read by prvsly_next_card_root()

/// What `Record` hears of a disk being written.
struct Told {
  std::vector<int> percents{};     ///< Each percent told, in order; none at the start.
  std::string name{};              ///< The file name told last; empty at the start.
};

/** @brief Keeps what a disk being written says, as `machine::BlankProgress`. */
void Record(void *context, std::string_view file, int percent) {
  Told &told = *static_cast<Told *>(context);
  told.percents.push_back(percent);
  told.name = file;
}

/**
 * @brief Makes the card: an empty folder.
 * @return `true` once it is there.
 */
bool MakeCard() {
  std::string pattern = (std::filesystem::temp_directory_path() / "prvsly-blank-disks-XXXXXX").string();
  if (mkdtemp(pattern.data()) == nullptr) {
    return false;
  }
  s_Root = pattern;
  return true;
}

/**
 * @brief A file's bytes.
 * @param path The file.
 * @return Its bytes; none for a file that isn't there.
 */
std::vector<char> Bytes(const std::filesystem::path &path) {
  std::ifstream file{path, std::ios::binary};
  return {std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
}

/**
 * @brief The names of the files in the card's disks folder.
 * @return Them, sorted.
 */
std::vector<std::string> Disks() {
  std::vector<std::string> names;
  for (const auto &entry : std::filesystem::directory_iterator{std::filesystem::path{s_Root} / "disks"}) {
    names.push_back(entry.path().filename().string());
  }
  std::ranges::sort(names);
  return names;
}

void TestMade() {
  const next::BlankDisk &floppy = prvsly::At(std::span{next::kFloppyBlanks}, kSmallest);
  Check(!std::filesystem::exists(std::filesystem::path{s_Root} / "disks"), kName, "the card has no disks folder to start with");
  std::array<char, kPathBytes> path{};
  Told told;
  Check(machine::MakeBlankDisk(floppy, path, Record, &told) == machine::BlankOutcome::Made, kName, "a blank floppy is made");
  const std::filesystem::path made = std::filesystem::path{s_Root} / "disks" / "blank720.fd";
  Check(std::string_view{path.data()} == made.string(), kName, "its path is the card's root, the disks folder and the name");
  const std::vector<char> bytes = Bytes(made);
  Check(bytes.size() == floppy.bytes && std::ranges::all_of(bytes, [](char byte) { return byte == 0; }), kName,
        "the image is the size of the table's, all zeros");
  Check(!told.percents.empty() && told.percents.front() == 0 && told.percents.back() == machine::kBlankDone &&
            std::ranges::is_sorted(told.percents) && std::ranges::adjacent_find(told.percents) == told.percents.end() &&
            told.name == "blank720.fd",
        kName, "the progress starts at 0, rises, ends at 100 and names the file");
  Check(machine::MakeBlankDisk(floppy, path) == machine::BlankOutcome::Made, kName, "a writer without a listener makes another");
}

void TestTaken() {
  const std::filesystem::path first = std::filesystem::path{s_Root} / "disks" / "blank720.fd";
  Check(Disks() == std::vector<std::string>{"blank720-2.fd", "blank720.fd"}, kName,
        "a name already taken is kept, and the next free one used");
  std::ofstream{first, std::ios::binary} << "kept";
  std::array<char, kPathBytes> path{};
  Check(machine::MakeBlankDisk(prvsly::At(std::span{next::kFloppyBlanks}, kSmallest), path) == machine::BlankOutcome::Made &&
            std::string_view{path.data()}.ends_with("blank720-3.fd") && Bytes(first).size() == 4,
        kName, "the third goes by -3, and the first is not written over");
  for (unsigned copy = 4; copy <= machine::kBlankCopies; ++copy) {
    std::ofstream{std::filesystem::path{s_Root} / "disks" / ("blank720-" + std::to_string(copy) + ".fd")} << "x";
  }
  const std::size_t before = Disks().size();
  Check(machine::MakeBlankDisk(prvsly::At(std::span{next::kFloppyBlanks}, kSmallest), path) == machine::BlankOutcome::NotCreated &&
            Disks().size() == before,
        kName, "with all 99 names taken none is made");
}

void TestDoesNotFit() {
  const std::size_t before = Disks().size();
  std::array<char, kTooSmall> path{};
  Check(machine::MakeBlankDisk(prvsly::At(std::span{next::kFloppyBlanks}, 1), path) == machine::BlankOutcome::NotCreated &&
            Disks().size() == before,
        kName, "a path that doesn't fit makes nothing");
}

void TestFullCard() {
  struct rlimit original {};
  getrlimit(RLIMIT_FSIZE, &original);
  signal(SIGXFSZ, SIG_IGN);
  const struct rlimit full {.rlim_cur = kFullCard, .rlim_max = original.rlim_max};
  setrlimit(RLIMIT_FSIZE, &full);
  const std::size_t before = Disks().size();
  std::array<char, kPathBytes> path{};
  const machine::BlankOutcome outcome = machine::MakeBlankDisk(prvsly::At(std::span{next::kFloppyBlanks}, 1), path);
  setrlimit(RLIMIT_FSIZE, &original);
  Check(outcome == machine::BlankOutcome::NotWritten && Disks().size() == before, kName,
        "a card that takes only part of the image gives not written, and the part is removed");
}

}  // namespace

extern "C" const char *prvsly_next_card_root() { return s_Root.c_str(); }

int main() {
  if (!MakeCard()) {
    Check(false, kName, "the test's card is made");
    return prvsly::test::Finish();
  }
  TestMade();
  TestTaken();
  TestDoesNotFit();
  TestFullCard();
  std::error_code ignored;
  std::filesystem::remove_all(s_Root, ignored);
  return prvsly::test::Finish();
}
