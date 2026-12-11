//
// config_text_test.cpp
//
// Tests which keys of a configuration another writer changed and its owner
// left as they were (KeptChanges() in core/settings/config_text.hpp), and
// that writing them over the owner's text gives back the other writer's
// values and the owner's own. The reading and the writing themselves are
// tested with the admin's cases in interface/admin-machine/previous_config_test.cpp
// and config_lines_test.cpp.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "core/settings/config_text.hpp"
#include "core/testing/check.hpp"

#include <algorithm>
#include <cstdio>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace {

using prvsly::Settings;
using prvsly::test::Check;

/// The test's name in the results.
constexpr const char *kName = "config text";

/// The owner's file as it last wrote it: the machine, its clock and a disk.
constexpr std::string_view kStored = "[System]\nnMachineType = 1\nnCpuFreq = 33\n\n[HardDisk]\nbDiskInserted0 = FALSE\n";
/// The same file with the machine and its clock changed by another writer.
constexpr std::string_view kOtherWrote = "[System]\nnMachineType = 2\nnCpuFreq = 25\n\n[HardDisk]\nbDiskInserted0 = FALSE\n";
/// What the owner writes after it inserted the disk itself, its machine as it had it.
constexpr std::string_view kOwnerWrites = "[System]\nnMachineType = 1\nnCpuFreq = 33\n\n[HardDisk]\nbDiskInserted0 = TRUE\n";
/// What the file is to hold afterwards: the other writer's machine and the owner's disk.
constexpr std::string_view kBothWrote = "[System]\nnMachineType = 2\nnCpuFreq = 25\n\n[HardDisk]\nbDiskInserted0 = TRUE\n";

/// A file somebody wrote by hand, its flag as `1`, which the owner reads as false.
constexpr std::string_view kHandWritten = "[System]\nnSCSI = 1\n";
/// The same flag as the owner writes it.
constexpr std::string_view kOwnersForm = "[System]\nnSCSI = FALSE\n";
/// The flag set by another writer.
constexpr std::string_view kSetByAnother = "[System]\nnSCSI = TRUE\n";

/**
 * @brief A text read as a configuration.
 * @param text The text; it outlives the settings.
 * @return Its settings; none where it does not read, which no text here is.
 */
Settings Read(std::string_view text) { return prvsly::ParseConfig(text).settings.value_or(Settings{}); }

/**
 * @brief The keys kept of four texts, as `KeptChanges()` reads them.
 * @param read The text the owner's settings stand in.
 * @param written The same settings as the owner writes them.
 * @param current The file before the owner writes.
 * @param own What the owner writes.
 * @param unit The sections kept together; none, the default, for every key on its own.
 * @return The kept keys; views into @p current, which outlives them.
 */
Settings Kept(std::string_view read, std::string_view written, std::string_view current, std::string_view own,
              std::span<const std::string_view> unit = {}) {
  return prvsly::KeptChanges({.read = Read(read), .written = Read(written), .current = Read(current), .own = Read(own)}, unit).kept;
}

/**
 * @brief What the owner's save leaves in the file: its text, the kept keys
 *        written over it and the dropped ones taken out, the machine as one unit.
 * @param read The text the owner's settings stand in, as it writes them too.
 * @param current The file before the owner writes.
 * @param own What the owner writes.
 * @return The file's text afterwards.
 */
std::string Saved(std::string_view read, std::string_view current, std::string_view own) {
  const prvsly::ConfigChanges changes =
      prvsly::KeptChanges({.read = Read(read), .written = Read(read), .current = Read(current), .own = Read(own)}, prvsly::kMachineSections);
  return prvsly::RemoveSettings(prvsly::ApplySettings(own, changes.kept).text, changes.dropped).text;
}

/// A file that names every ROM there is, as the Python admin's tests hold it (`NAMING_ROMS`).
constexpr std::string_view kNamingRoms =
    "[ROM]\nszRom030FileName = /usr/share/previous/Rev_1.0_v41.BIN\nszRom040FileName = /usr/share/previous/Rev_2.5_v66.BIN\n"
    "szRomTurboFileName = /usr/share/previous/ND_step1_v43.BIN\nbUseCustomMac = FALSE\n\n"
    "[Dimension]\nbEnabled0 = TRUE\nszRomFileName0 = /usr/share/previous/ND_step1_v43.BIN\n"
    "szRomFileName1 = /usr/share/previous/ND_step1_v43.BIN\nszRomFileName2 = /usr/share/previous/ND_step1_v43.BIN\n\n"
    "[System]\nnMachineType = 1\n";
/// What the Python admin's `forget_roms()` leaves of it: 6 lines fewer.
constexpr std::string_view kNamingRomsForgotten = "[ROM]\nbUseCustomMac = FALSE\n\n[Dimension]\nbEnabled0 = TRUE\n\n[System]\nnMachineType = 1\n";

/** @brief The ROMs are taken out as the Python admin's `forget_roms()` takes them out, case by case of its tests. */
void TestForgetRoms() {
  const prvsly::AppliedConfig every = prvsly::ForgetRoms(kNamingRoms);
  Check(every.text == kNamingRomsForgotten && every.changed == 6, kName, "every ROM a file names is taken out, and nothing else");
  constexpr std::string_view kNoRom = "[System]\r\nnMachineType = 1\r\n";
  const prvsly::AppliedConfig none = prvsly::ForgetRoms(kNoRom);
  Check(none.text == kNoRom && none.changed == 0, kName, "a file that names no ROM is left exactly as it was");
  const prvsly::AppliedConfig emptied =
      prvsly::ForgetRoms("[System]\nnMachineType = 1\n\n[ROM]\nszRomTurboFileName = /usr/share/previous/ND_step1_v43.BIN\n");
  Check(emptied.text == "[System]\nnMachineType = 1\n" && emptied.changed == 3, kName,
        "a last section left empty goes with its last key, header and the blank line before it");
  const prvsly::AppliedConfig empty = prvsly::ForgetRoms("[System]\nnMachineType = 1\n\n[ROM]\n");
  Check(empty.text == "[System]\nnMachineType = 1\n\n[ROM]\n" && empty.changed == 0, kName, "a section that was empty already stays");
  Check(prvsly::ForgetRoms("[Printer]\nszRomTurboFileName = kept\n").changed == 0, kName, "a ROM key's name in another section is another key");
}

/// The file as Previous last wrote it: machine M0 with its ROM.
constexpr std::string_view kWithRom =
    "[System]\nnMachineType = 1\nbTurbo = TRUE\n\n[ROM]\nszRom030FileName = roms/Rev_1.0_v41.BIN\n"
    "szRomTurboFileName = roms/Rev_1.0_v41.BIN\nbUseCustomMac = FALSE\n\n[HardDisk]\nbDiskInserted0 = FALSE\n";
/// The admin's machine A written over it, its ROMs taken out.
constexpr std::string_view kChosenWithoutRom =
    "[System]\nnMachineType = 0\nbTurbo = FALSE\n\n[ROM]\nbUseCustomMac = FALSE\n\n[HardDisk]\nbDiskInserted0 = FALSE\n";
/// What Previous saves afterwards from its memory: M0 with its ROM, and a disk inserted.
constexpr std::string_view kOwnWithRom =
    "[System]\nnMachineType = 1\nbTurbo = TRUE\n\n[ROM]\nszRom030FileName = roms/Rev_1.0_v41.BIN\n"
    "szRomTurboFileName = roms/Rev_1.0_v41.BIN\nbUseCustomMac = FALSE\n\n[HardDisk]\nbDiskInserted0 = TRUE\n";
/// What the file is to hold then: machine A without a ROM, and the disk inserted.
constexpr std::string_view kChosenSaved =
    "[System]\nnMachineType = 0\nbTurbo = FALSE\n\n[ROM]\nbUseCustomMac = FALSE\n\n[HardDisk]\nbDiskInserted0 = TRUE\n";

/** @brief A ROM taken out with a machine stays out through the owner's save, which writes the machine whole. */
void TestForgottenRomStaysOut() {
  Check(Saved(kWithRom, kChosenWithoutRom, kOwnWithRom) == kChosenSaved, kName,
        "the admin's machine and its forgotten ROM stay through Previous's save, with Previous's disk");
  Check(Saved(kWithRom, "[System]\nnMachineType = 1\nbTurbo = TRUE\n\n[ROM]\nbUseCustomMac = FALSE\n\n[HardDisk]\nbDiskInserted0 = FALSE\n",
              kOwnWithRom) == "[System]\nnMachineType = 1\nbTurbo = TRUE\n\n[ROM]\nbUseCustomMac = FALSE\n\n[HardDisk]\nbDiskInserted0 = TRUE\n",
        kName, "a ROM another writer took out alone is a change of the machine, and stays out");
}

/// The machine Previous last wrote: a NeXTcube Turbo with 32 MB banks.
constexpr std::string_view kMachineBefore =
    "[System]\nnMachineType = 1\nbTurbo = TRUE\nbColor = FALSE\nnCpuFreq = 33\n\n"
    "[Memory]\nnMemoryBankSize0 = 32\nnMemoryBankSize1 = 32\n\n"
    "[ROM]\nszRomTurboFileName = roms/Rev_3.3_v74.BIN\n\n[HardDisk]\nbDiskInserted0 = FALSE\n";
/// Machine A, which the admin writes into the file: a NeXTstation Color with 16 MB banks.
constexpr std::string_view kMachineA =
    "[System]\nnMachineType = 2\nbTurbo = FALSE\nbColor = TRUE\nnCpuFreq = 25\n\n"
    "[Memory]\nnMemoryBankSize0 = 16\nnMemoryBankSize1 = 16\n\n"
    "[ROM]\nszRomTurboFileName = roms/Rev_3.3_v74.BIN\n\n[HardDisk]\nbDiskInserted0 = FALSE\n";
/// Machine B, which the Control Board then saves from Previous's memory: a plain
/// NeXTcube with 8 MB banks and the 68040 ROM, its disk inserted.
constexpr std::string_view kMachineB =
    "[System]\nnMachineType = 1\nbTurbo = FALSE\nbColor = FALSE\nnCpuFreq = 25\n\n"
    "[Memory]\nnMemoryBankSize0 = 8\nnMemoryBankSize1 = 8\n\n"
    "[ROM]\nszRomTurboFileName = roms/Rev_2.5_v66.BIN\n\n[HardDisk]\nbDiskInserted0 = TRUE\n";

/**
 * @brief The keys of the machine's sections in a text, as one text each.
 * @param text A configuration's text.
 * @return Each key of `kMachineSections` as `section/key=value`, a line each, in the text's order.
 */
std::string MachineOf(std::string_view text) {
  const Settings settings = Read(text);
  std::string machine;
  for (const prvsly::Setting &setting : settings.entries) {
    if (std::ranges::find(prvsly::kMachineSections, setting.section) != prvsly::kMachineSections.end()) {
      machine += std::string(setting.section) + "/" + std::string(setting.key) + "=" + setting.value + "\n";
    }
  }
  return machine;
}

/** @brief The machine is one unit: the admin's A and the menu's B never mix, and the disk stays the owner's. */
void TestMachineUnit() {
  const Settings kept = Kept(kMachineBefore, kMachineBefore, kMachineA, kMachineB, prvsly::kMachineSections);
  const std::string saved = prvsly::ApplySettings(kMachineB, kept).text;
  const std::string machine = MachineOf(saved);
  const bool one_machine = machine == MachineOf(kMachineA) || machine == MachineOf(kMachineB);
  if (!one_machine) {
    std::fputs(("the machine saved:\n" + machine).c_str(), stdout);
  }
  Check(one_machine, kName, "the admin's machine A and the menu's machine B give exactly A or exactly B, never a mix");
  Check(machine == MachineOf(kMachineA), kName, "the other writer changed the machine since the owner read the file, so its whole machine is kept");
  Check(prvsly::ValueOf(Read(saved), "HardDisk", "bDiskInserted0") == std::optional<std::string_view>{"TRUE"}, kName,
        "a key outside the machine stays the owner's, its disk inserted");
  Check(MachineOf(prvsly::ApplySettings(kMachineB, Kept(kMachineBefore, kMachineBefore, kMachineBefore, kMachineB, prvsly::kMachineSections)).text) ==
            MachineOf(kMachineB),
        kName, "where nobody else changed the machine, the owner's machine B is written whole");
}

/**
 * @brief Whether settings hold exactly one key, with a value.
 * @param settings The settings.
 * @param section Its section.
 * @param key The key.
 * @param value Its value.
 * @return `true` if they hold that key alone.
 */
bool OnlyKey(const Settings &settings, std::string_view section, std::string_view key, std::string_view value) {
  return settings.entries.size() == 1 && prvsly::ValueOf(settings, section, key) == std::optional<std::string_view>{value};
}

/** @brief Another writer's keys are kept, the owner's own change stays, and the two written together make one file. */
void TestOtherWriter() {
  const Settings kept = Kept(kStored, kStored, kOtherWrote, kOwnerWrites);
  Check(kept.entries.size() == 2 && prvsly::ValueOf(kept, "System", "nMachineType") == std::optional<std::string_view>{"2"} &&
            prvsly::ValueOf(kept, "System", "nCpuFreq") == std::optional<std::string_view>{"25"},
        kName, "the keys another writer changed, and the owner did not, are kept with the other writer's values");
  Check(prvsly::ApplySettings(kOwnerWrites, kept).text == kBothWrote, kName,
        "written over the owner's text, they give the other writer's machine and the owner's disk");
  Check(Kept(kStored, kStored, kStored, kOwnerWrites).entries.empty(), kName, "nothing is kept where nobody else changed the file");
  Check(Kept(kStored, kStored, kOtherWrote, kOtherWrote).entries.empty(), kName,
        "nothing is kept where the owner writes the other writer's values itself");
}

/** @brief A text the owner writes in a form of its own is the owner's until somebody else changes it. */
void TestOwnersForm() {
  Check(Kept(kHandWritten, kOwnersForm, kHandWritten, kOwnersForm).entries.empty(), kName,
        "a key as the owner read it is not kept, though the owner writes it in another form");
  Check(OnlyKey(Kept(kHandWritten, kOwnersForm, kSetByAnother, kOwnersForm), "System", "nSCSI", "TRUE"), kName,
        "a key another writer changed after the owner read it is kept, whatever form the owner writes it in");
  Check(OnlyKey(Kept("[System]\nnMachineType = 1\n", "[System]\nnMachineType = 1\nnSCSI = FALSE\n", "[System]\nnMachineType = 1\nnSCSI = TRUE\n",
                     "[System]\nnMachineType = 1\nnSCSI = FALSE\n"),
                "System", "nSCSI", "TRUE"),
        kName, "a key the file lacked when the owner read it, and another writer added, is kept");
}

/** @brief A key both changed is the owner's; keys the owner does not write, and `DEFAULT`'s, are nobody's. */
void TestOwnerAndEdges() {
  Check(Kept("[System]\nnCpuFreq = 33\n", "[System]\nnCpuFreq = 33\n", "[System]\nnCpuFreq = 25\n", "[System]\nnCpuFreq = 40\n").entries.empty(),
        kName, "a key the owner changed as well stays the owner's, the later change");
  Check(Kept("[System]\nnCpuFreq = 33\n", "[System]\nnCpuFreq = 33\n", "[System]\nnCpuFreq = 33\nbExtra = TRUE\n", "[System]\nnCpuFreq = 33\n")
            .entries.empty(),
        kName, "a key the owner does not write is not kept");
  Check(Kept("[System]\nnCpuFreq = 33\n", "[System]\nnCpuFreq = 33\n", "[DEFAULT]\nnCpuFreq = 25\n[System]\nnCpuFreq = 33\n",
             "[System]\nnCpuFreq = 33\n")
            .entries.empty(),
        kName, "a key of DEFAULT is never kept");
  constexpr std::string_view kTwoSections = "[Memory]\nnMemoryBankSize0 = 16\n[Dimension]\nnMemoryBankSize0 = 0\n";
  Check(OnlyKey(Kept(kTwoSections, kTwoSections, "[Memory]\nnMemoryBankSize0 = 16\n[Dimension]\nnMemoryBankSize0 = 4\n", kTwoSections),
                "Dimension", "nMemoryBankSize0", "4"),
        kName, "a key is kept in the section it was changed in, and not in another that holds a key of its name");
}

}  // namespace

int main() {
  TestOtherWriter();
  TestOwnersForm();
  TestOwnerAndEdges();
  TestMachineUnit();
  TestForgetRoms();
  TestForgottenRomStaysOut();
  return prvsly::test::Finish();
}
