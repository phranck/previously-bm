//
// config_lines_test.cpp
//
// Tests how previous.cfg is written line by line (ApplySettings() in
// core/settings/config_text.hpp, and ApplySettled() in
// previous_config.hpp). The cases are those of the Python admin's
// tests/test_config.py about write(), and every expected text is what the
// Python admin's config.write() made of the same text, run with python3 -I in
// an empty folder on 2 November 2026. And how the emulator's save after the
// Control Board closes keeps a machine the admin wrote meanwhile whole
// (KeptText() in core/settings/config_text.hpp).
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/admin-machine/previous_config.hpp"
#include "core/settings/config_text.hpp"
#include "core/testing/check.hpp"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>

namespace {

using prvsly::AddSetting;
using prvsly::AppliedConfig;
using prvsly::ApplySettings;
using prvsly::Settings;
using prvsly::test::Check;
namespace admin = prvsly::admin;

constexpr const char *kName = "config lines";

/// A catalogue machine written into a text.
AppliedConfig Written(std::string_view text, std::string_view identifier) {
  return admin::ApplySettled(text, admin::Settle(admin::FindMachine(identifier)->machine));
}

/// Settings of one key, or two in the order given.
Settings Keys(std::string_view section, std::string_view key, std::string_view value, std::string_view second_section = {},
              std::string_view second_key = {}, std::string_view second_value = {}) {
  Settings settings;
  AddSetting(settings, section, key, std::string(value));
  if (!second_section.empty()) {
    AddSetting(settings, second_section, second_key, std::string(second_value));
  }
  return settings;
}

/// A cube with a turbo board and a NeXTdimension, as the Python tests hold it.
constexpr std::string_view kCubeTurboWithDimension = R"(
[System]
nMachineType = 1
bColor = FALSE
bTurbo = TRUE
bNBIC = TRUE
nSCSI = TRUE
nRTC = TRUE
nCpuLevel = 4
nCpuFreq = 33
n_FPUType = 68040

[Memory]
nMemoryBankSize0 = 32
nMemoryBankSize1 = 32
nMemoryBankSize2 = 32
nMemoryBankSize3 = 32

[HardDisk]
szImageName0 = /home/next/nextstep/NS33_2GB.dd
nDeviceType0 = 1
bDiskInserted0 = TRUE
szImageName1 = /home/next/
bDiskInserted1 = FALSE

[Dimension]
bEnabled0 = TRUE
)";

/// What config.write() made of it for the NeXTstation Turbo Color Nitro: 36 lines changed.
constexpr std::string_view kNitroStationWritten = R"(
[System]
nMachineType = 2
bColor = TRUE
bTurbo = TRUE
bNBIC = FALSE
nSCSI = TRUE
nRTC = TRUE
nCpuLevel = 4
nCpuFreq = 40
n_FPUType = 68040
nDSPType = 2
bDSPMemoryExpansion = TRUE
bADB = TRUE

[Memory]
nMemoryBankSize0 = 32
nMemoryBankSize1 = 32
nMemoryBankSize2 = 32
nMemoryBankSize3 = 32
nMemorySpeed = 1

[HardDisk]
szImageName0 = /home/next/nextstep/NS33_2GB.dd
nDeviceType0 = 1
bDiskInserted0 = TRUE
szImageName1 = /home/next/
bDiskInserted1 = FALSE

[Dimension]
bEnabled0 = FALSE
nMemoryBankSize00 = 0
nMemoryBankSize01 = 0
nMemoryBankSize02 = 0
nMemoryBankSize03 = 0
bEnabled1 = FALSE
nMemoryBankSize10 = 0
nMemoryBankSize11 = 0
nMemoryBankSize12 = 0
nMemoryBankSize13 = 0
bEnabled2 = FALSE
nMemoryBankSize20 = 0
nMemoryBankSize21 = 0
nMemoryBankSize22 = 0
nMemoryBankSize23 = 0
nConsoleSlot = 0

[Floppy]
bDriveConnected0 = TRUE
bDriveConnected1 = FALSE
bDriveConnected2 = FALSE
bDriveConnected3 = FALSE

[MagnetoOptical]
bDriveConnected0 = FALSE
bDriveConnected1 = FALSE

[Ethernet]
bEthernetConnected = TRUE
bTwistedPair = FALSE

[Printer]
bPrinterConnected = FALSE

[Screen]
nMode = 0
nSingleModeSlot = 0

[Boot]
bEnableSoundTest = FALSE
)";

/// A file edited by hand: CRLF, a comment, a key written with ":", a key
/// twice, blank lines, a section between, and no line end at the end.
constexpr std::string_view kMessy =
    "# Previous's file, edited by hand\r\n[System]\r\nnMachineType=1\r\n  nCpuLevel   =   4\r\n"
    "; a comment = with an equals sign\r\nnCpuFreq: 33\r\nnMachineType = 1\r\n\r\n\r\n[Screen]\r\nbFullScreen = TRUE\r\n\r\n"
    "[Memory]\r\nnMemoryBankSize0 = 32";

/// What config.write() made of it for the NeXT Computer: 45 lines changed.
constexpr std::string_view kMessyWritten = R"(# Previous's file, edited by hand
[System]
nMachineType = 0
nCpuLevel = 3
; a comment = with an equals sign
nCpuFreq: 33
nMachineType = 1
nCpuFreq = 25
n_FPUType = 68882
bTurbo = FALSE
bColor = FALSE
nRTC = FALSE
nSCSI = FALSE
bNBIC = TRUE
nDSPType = 2
bDSPMemoryExpansion = FALSE
bADB = FALSE


[Screen]
bFullScreen = TRUE
nMode = 0
nSingleModeSlot = 0

[Memory]
nMemoryBankSize0 = 16
nMemoryBankSize1 = 16
nMemoryBankSize2 = 16
nMemoryBankSize3 = 16
nMemorySpeed = 1

[Dimension]
bEnabled0 = FALSE
nMemoryBankSize00 = 0
nMemoryBankSize01 = 0
nMemoryBankSize02 = 0
nMemoryBankSize03 = 0
bEnabled1 = FALSE
nMemoryBankSize10 = 0
nMemoryBankSize11 = 0
nMemoryBankSize12 = 0
nMemoryBankSize13 = 0
bEnabled2 = FALSE
nMemoryBankSize20 = 0
nMemoryBankSize21 = 0
nMemoryBankSize22 = 0
nMemoryBankSize23 = 0
nConsoleSlot = 0

[Floppy]
bDriveConnected0 = FALSE
bDriveConnected1 = FALSE
bDriveConnected2 = FALSE
bDriveConnected3 = FALSE

[MagnetoOptical]
bDriveConnected0 = TRUE
bDriveConnected1 = FALSE

[Ethernet]
bEthernetConnected = TRUE
bTwistedPair = FALSE

[Printer]
bPrinterConnected = FALSE

[Boot]
bEnableSoundTest = FALSE
)";

/// What config.write() made of `"[System]\n"` for the NeXTcube Turbo with
/// NeXTdimension: 45 lines changed.
constexpr std::string_view kHeaderOnlyWritten = R"([System]
nMachineType = 1
nCpuLevel = 4
nCpuFreq = 33
n_FPUType = 68040
bTurbo = TRUE
bColor = FALSE
nRTC = TRUE
nSCSI = TRUE
bNBIC = TRUE
nDSPType = 2
bDSPMemoryExpansion = TRUE
bADB = TRUE

[Dimension]
bEnabled0 = TRUE
nMemoryBankSize00 = 16
nMemoryBankSize01 = 16
nMemoryBankSize02 = 0
nMemoryBankSize03 = 0
bEnabled1 = FALSE
nMemoryBankSize10 = 0
nMemoryBankSize11 = 0
nMemoryBankSize12 = 0
nMemoryBankSize13 = 0
bEnabled2 = FALSE
nMemoryBankSize20 = 0
nMemoryBankSize21 = 0
nMemoryBankSize22 = 0
nMemoryBankSize23 = 0
nConsoleSlot = 2

[Memory]
nMemoryBankSize0 = 32
nMemoryBankSize1 = 32
nMemoryBankSize2 = 32
nMemoryBankSize3 = 32
nMemorySpeed = 1

[Floppy]
bDriveConnected0 = TRUE
bDriveConnected1 = FALSE
bDriveConnected2 = FALSE
bDriveConnected3 = FALSE

[MagnetoOptical]
bDriveConnected0 = FALSE
bDriveConnected1 = FALSE

[Ethernet]
bEthernetConnected = TRUE
bTwistedPair = FALSE

[Printer]
bPrinterConnected = FALSE

[Screen]
nMode = 0
nSingleModeSlot = 2

[Boot]
bEnableSoundTest = FALSE
)";

/// The start of what config.write() made of an empty text for the NeXTcube,
/// 45 lines changed: each section after a blank line, the first too.
constexpr std::string_view kEmptyWrittenStart = "\n[System]\nnMachineType = 1\nnCpuLevel = 4\nnCpuFreq = 25\n";

/// And its end.
constexpr std::string_view kEmptyWrittenEnd = "\n[Screen]\nnMode = 0\nnSingleModeSlot = 0\n\n[Boot]\nbEnableSoundTest = FALSE\n";

void TestMachines() {
  const AppliedConfig nitro = Written(kCubeTurboWithDimension, "nextstation-turbo-color-nitro");
  Check(nitro.text == kNitroStationWritten && nitro.changed == 36, kName,
        "a machine written over another is what the Python admin writes, byte for byte, 36 lines changed");
  const AppliedConfig messy = Written(kMessy, "next-computer");
  Check(messy.text == kMessyWritten && messy.changed == 45, kName,
        "a file edited by hand keeps its comments, its other keys and its shape, and its lines end in \\n");
  const AppliedConfig header = Written("[System]\n", "nextcube-turbo-dimension");
  Check(header.text == kHeaderOnlyWritten && header.changed == 45, kName, "a file of one header gets every section after it");
  const AppliedConfig empty = Written("", "nextcube");
  Check(empty.text.starts_with(kEmptyWrittenStart) && empty.text.ends_with(kEmptyWrittenEnd) && empty.changed == 45, kName,
        "an empty file gets every section, each after a blank line");
  const AppliedConfig again = Written(nitro.text, "nextstation-turbo-color-nitro");
  Check(again.text == nitro.text && again.changed == 0, kName, "writing the machine a file holds changes no line");
  // The ROMs go with the machine they were given for, as the Python admin's change.py takes them out after its write.
  const AppliedConfig computer = Written(std::string(kNitroStationWritten) + "\n[ROM]\nszRom030FileName = roms/Rev_1.0_v41.BIN\n"
                                         "szRomTurboFileName = roms/Rev_1.0_v41.BIN\nbUseCustomMac = FALSE\n",
                                         "next-computer");
  Check(computer.text.find("szRom") == std::string::npos && computer.text.ends_with("\n[ROM]\nbUseCustomMac = FALSE\n"), kName,
        "a machine chosen takes every ROM key out of the file and leaves the rest of the ROM section");
  const AppliedConfig cube = Written(computer.text + "[Dimension]\n", "nextcube-turbo");
  Check(cube.text.find("szRom") == std::string::npos, kName, "choosing the next machine names no ROM either, so each starts on its own kind");
}

/// The ROM keys as Previous's save writes them, one of each kind, which the
/// admin's write takes out (`ForgetRoms()`).
constexpr std::string_view kSavedRoms =
    "\n[ROM]\nszRom030FileName = roms/Rev_1.0_v41.BIN\nszRom040FileName = roms/Rev_2.5_v66.BIN\n"
    "szRomTurboFileName = roms/Rev_1.0_v41.BIN\n";

/**
 * @brief The keys of the machine's sections in a text, as one text.
 * @param text A configuration's text.
 * @return Each key of `kMachineSections` as `section/key=value`, a line each,
 *         in the text's order.
 */
std::string MachineKeys(std::string_view text) {
  const Settings settings = prvsly::ParseConfig(text).settings.value_or(Settings{});
  std::string machine;
  for (const prvsly::Setting &setting : settings.entries) {
    if (std::ranges::find(prvsly::kMachineSections, setting.section) != prvsly::kMachineSections.end()) {
      machine += std::string(setting.section) + "/" + std::string(setting.key) + "=" + setting.value + "\n";
    }
  }
  return machine;
}

/** @brief The Control Board's close saves Previous's machine over the file, and the admin's machine written meanwhile stays whole. */
void TestCloseAfterAdmin() {
  // Previous runs a NeXTcube and saved it, its ROMs named; the admin then
  // chooses the NeXTstation Turbo Color; the Control Board closes on a NeXT
  // Computer and Previous saves that, its ROMs named again.
  const std::string read = Written("", "nextcube").text + std::string(kSavedRoms);
  const std::string current = Written(read, "nextstation-turbo-color").text;
  const std::string own = Written(read, "next-computer").text + std::string(kSavedRoms);
  const std::optional<AppliedConfig> saved =
      prvsly::KeptText({.read = read, .written = read, .current = current, .own = own}, prvsly::kMachineSections);
  Check(saved && MachineKeys(saved->text) == MachineKeys(current) && saved->text.find("szRom") == std::string::npos, kName,
        "a machine the admin wrote meanwhile stays whole through the save after the menu closes, its ROMs forgotten");
  const std::optional<AppliedConfig> alone =
      prvsly::KeptText({.read = read, .written = read, .current = read, .own = own}, prvsly::kMachineSections);
  Check(alone && alone->changed == 0 && alone->text == own, kName, "where nobody wrote the file meanwhile, the menu's machine is saved whole");
  Check(!prvsly::KeptText({.read = read, .written = read, .current = "a line before any header\n", .own = own}, prvsly::kMachineSections),
        kName, "a file that does not read as a configuration is left as Previous saved it");
}

void TestKeys() {
  const AppliedConfig lacking =
      ApplySettings("[Screen]\nbFullScreen = TRUE\n\n[Printer]\nbPrinterConnected = FALSE\n", Keys("Screen", "nSingleModeSlot", "2"));
  Check(lacking.text == "[Screen]\nbFullScreen = TRUE\nnSingleModeSlot = 2\n\n[Printer]\nbPrinterConnected = FALSE\n" && lacking.changed == 1,
        kName, "a key a section lacks goes into that section, before the blank line that parts it from the next");
  const AppliedConfig last = ApplySettings("[System]\nnMachineType = 1\n\n[Printer]\nbPrinterConnected = FALSE",
                                                  Keys("Printer", "bPrinterConnected", "TRUE", "System", "bADB", "TRUE"));
  Check(last.text == "[System]\nnMachineType = 1\nbADB = TRUE\n\n[Printer]\nbPrinterConnected = TRUE\n" && last.changed == 2, kName,
        "a key for the last section goes at its end, and a last line without its line end does not swallow it");
  const AppliedConfig section = ApplySettings("[System]\nnMachineType = 1\n", Keys("Sound", "bEnableSound", "FALSE"));
  Check(section.text == "[System]\nnMachineType = 1\n\n[Sound]\nbEnableSound = FALSE\n" && section.changed == 1, kName,
        "a section the file lacks is added with its header");
  const AppliedConfig twice = ApplySettings("[System]\nnMachineType = 1\n[System]\nnMachineType = 2\n",
                                                   Keys("System", "nMachineType", "3", "System", "bADB", "TRUE"));
  Check(twice.text == "[System]\nnMachineType = 3\nbADB = TRUE\n[System]\nnMachineType = 2\n" && twice.changed == 2, kName,
        "a section that stands twice gets its keys in the first");
  const AppliedConfig same = ApplySettings("[System]\nnMachineType = 1\n", Keys("System", "nMachineType", "1"));
  Check(same.text == "[System]\nnMachineType = 1\n" && same.changed == 0, kName, "a key that already holds its value changes nothing");
  const AppliedConfig unended = ApplySettings("[System]\nnMachineType = 1", Keys("System", "bADB", "TRUE"));
  const AppliedConfig unended_section = ApplySettings("[System]\nnMachineType = 1", Keys("Sound", "bEnableSound", "FALSE"));
  Check(unended.text == "[System]\nnMachineType = 1\nbADB = TRUE\n" && unended.changed == 1 &&
            unended_section.text == "[System]\nnMachineType = 1\n\n[Sound]\nbEnableSound = FALSE\n" && unended_section.changed == 1,
        kName, "a last line without its line end gets one before a key or a section follows it");
  const AppliedConfig comment = ApplySettings("[System]\nnMachineType = 1\n# end", Keys("System", "nMachineType", "1"));
  const AppliedConfig comment_section = ApplySettings("[System]\nnMachineType = 1\n# end", Keys("Sound", "bEnableSound", "FALSE"));
  Check(comment.text == "[System]\nnMachineType = 1\n# end" && comment.changed == 0 &&
            comment_section.text == "[System]\nnMachineType = 1\n# end\n\n[Sound]\nbEnableSound = FALSE\n" && comment_section.changed == 1,
        kName, "a last line nothing follows keeps its missing line end");
  const AppliedConfig other = ApplySettings("[Memory]\nnMemoryBankSize0 = 32\n[Dimension]\nnMemoryBankSize0 = 32\n",
                                                   Keys("Dimension", "nMemoryBankSize0", "4"));
  Check(other.text == "[Memory]\nnMemoryBankSize0 = 32\n[Dimension]\nnMemoryBankSize0 = 4\n", kName,
        "a key is written in its own section and not in another of the same name");
}

}  // namespace

int main() {
  TestMachines();
  TestCloseAfterAdmin();
  TestKeys();
  return prvsly::test::Finish();
}
