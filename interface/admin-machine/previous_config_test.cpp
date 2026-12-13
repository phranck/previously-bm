//
// previous_config_test.cpp
//
// Tests how previous.cfg is read and told apart
// (interface/admin-machine/previous_config.hpp): the reading as Python's
// configparser reads it, the machine and the disk a file describes, and which
// machine a file holds. The cases are those of the Python admin's
// tests/test_config.py about read(), describe() and matching(), and the
// expectations about configparser come from running it on the same texts.
//
//   make -f scripts/build/host_tests.mk test
//
// This file is part of Previously. See LICENSE for licensing details.
//

#include "interface/admin-machine/previous_config.hpp"
#include "core/testing/check.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace {

using prvsly::ConfigProblem;
using prvsly::Settings;
using prvsly::test::Check;
namespace admin = prvsly::admin;

constexpr const char *kName = "previous config";

/// A cube with a turbo board and a NeXTdimension, cut from a file Previous wrote.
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

/// A station without a turbo board, the same way.
constexpr std::string_view kPlainStation = R"(
[System]
nMachineType = 2
bColor = TRUE
bTurbo = FALSE
bNBIC = FALSE
nSCSI = TRUE
nRTC = TRUE
nCpuLevel = 1
nCpuFreq = 25
n_FPUType = 68040

[Memory]
nMemoryBankSize0 = 16
nMemoryBankSize1 = 16
nMemoryBankSize2 = 0
nMemoryBankSize3 = 0

[HardDisk]
bDiskInserted0 = FALSE

[Dimension]
bEnabled0 = FALSE
)";

/// A text read; an empty set of settings where it does not read.
Settings Read(std::string_view text) { return prvsly::ParseConfig(text).settings.value_or(Settings{}); }

/// A value, or `"<none>"`.
std::string Value(const Settings &settings, std::string_view section, std::string_view key) {
  const auto value = prvsly::ValueOf(settings, section, key);
  return value ? std::string(*value) : std::string("<none>");
}

/// The eleven, settled, in the catalogue's order.
std::vector<admin::SettledMachine> Catalogue() {
  std::vector<admin::SettledMachine> machines;
  for (const admin::CatalogueMachine &entry : admin::kCatalogue) {
    machines.push_back(admin::Settle(entry.machine));
  }
  return machines;
}

/// The identifier of the catalogue machine a text holds, or `"<none>"`.
std::string Matching(std::string_view text) {
  const std::vector<admin::SettledMachine> machines = Catalogue();
  const auto found = admin::MatchFile(Read(text), machines);
  return found ? std::string(admin::kCatalogue.at(*found).identifier) : std::string("<none>");
}

/// A catalogue machine written into a text.
std::string Written(std::string_view text, std::string_view identifier) {
  return admin::ApplySettled(text, admin::Settle(admin::FindMachine(identifier)->machine)).text;
}

void TestReadingAFile() {
  const admin::FileDescription cube = admin::DescribeFile(Read(kCubeTurboWithDimension));
  Check(cube.machine.model == "NeXTcube" && cube.machine.turbo && cube.machine.cpu == "68040" && cube.machine.mhz == 33 &&
            cube.machine.memory_mb == 128 && cube.disk == "NS33_2GB.dd" && cube.machine.dimension,
        kName, "a cube with a turbo board and a NeXTdimension is read");
  Check(cube.machine.dimension && !cube.machine.colour && cube.machine.enclosure == "cube", kName,
        "a seated board travels as a fact, and a cube is reported as a cube");
  const admin::FileDescription station = admin::DescribeFile(Read(kPlainStation));
  Check(station.machine.model == "NeXTstation" && !station.machine.turbo && station.machine.memory_mb == 32 && station.machine.colour &&
            !station.machine.dimension && station.machine.enclosure == "station" && !station.disk,
        kName, "a station without a board is read, as a station, booting no disk");
  Check(admin::DescribeFile(Read("[System]\nnMachineType = 0\n")).machine.enclosure == "cube", kName,
        "the 1988 machine stands in the cube's case");
  const admin::FileDescription sparse = admin::DescribeFile(Read("[System]\nnMachineType = 0\n"));
  Check(sparse.machine.model == "NeXT Computer" && sparse.machine.memory_mb == 0 && !sparse.disk, kName,
        "a configuration missing sections still answers");
  const admin::FileDescription computer = admin::DescribeFile(Read("\n[System]\nnMachineType = 0\nbTurbo = TRUE\n"));
  Check(computer.machine.model == "NeXT Computer" && computer.machine.kind == admin::MachineType::kNextComputer, kName, "the 1988 machine is reported as itself");
  Check(cube.machine.rtc == "MCCS1850" && cube.machine.scsi == "NCR53C90A" && cube.machine.nbic, kName, "the three chips are named");
  const admin::FileDescription plain =
      admin::DescribeFile(Read("\n[System]\nnMachineType = 2\nbTurbo = FALSE\nnRTC = FALSE\nnSCSI = TRUE\nbNBIC = FALSE\n"));
  Check(plain.machine.rtc == "MC68HC68T1" && plain.machine.scsi == "NCR53C90A" && !plain.machine.nbic, kName,
        "a machine without those chips says the others");
}

void TestDisks() {
  Check(admin::DiskBooted(Read("[HardDisk]\nszImageName0 = /home/next/nextstep/nextstep-3.3.dd\nnDeviceType0 = 1\nbDiskInserted0 = TRUE\n")) ==
            "nextstep-3.3.dd",
        kName, "the disk the machine boots is named without its folder");
  Check(!admin::DiskBooted(Read("[HardDisk]\nbDiskInserted0 = FALSE\n")) && !admin::DiskBooted(Read("[System]\n")), kName,
        "a machine with no disk in it boots nothing");
  Check(admin::DiskBooted(Read("[HardDisk]\nszImageName0 = /home/next/\nbDiskInserted0 = FALSE\n"
                               "szImageName1 = /home/next/nextstep/openstep-4.2.dd\nbDiskInserted1 = TRUE\n")) == "openstep-4.2.dd",
        kName, "the second slot is read where the first is empty");
  Check(admin::DiskBooted(Read("[HardDisk]\nbDiskInserted0 = TRUE\nszImageName1 = b.dd\nbDiskInserted1 = TRUE\n")) == std::nullopt &&
            admin::DiskBooted(Read("[HardDisk]\nszImageName0 = /home/next/\nbDiskInserted0 = true\n")) == "" &&
            admin::DiskBooted(Read("[HardDisk]\nszImageName6 = plain.dd\nbDiskInserted6 = TRUE\n")) == "plain.dd" &&
            !admin::DiskBooted(Read("[HardDisk]\nszImageName7 = past.dd\nbDiskInserted7 = TRUE\n")),
        kName, "the first inserted slot decides, a folder's name is empty, and the seven slots are all there are");
}

void TestStartDisk() {
  const prvsly::AppliedConfig applied = admin::ApplyStartDisk(Written("", "nextstation"), "/disks/nextstep-3.3.dd");
  const Settings read = Read(applied.text);
  Check(admin::DiskBooted(read) == "nextstep-3.3.dd" && Value(read, "HardDisk", "szImageName0") == "/disks/nextstep-3.3.dd" &&
            Value(read, "HardDisk", "nDeviceType0") == "1" && Value(read, "HardDisk", "bDiskInserted0") == "TRUE" &&
            Value(read, "Boot", "nBootDevice") == "1",
        kName, "the start disk is the hard disk of the first SCSI target, which the machine starts from");
  Check(Matching(applied.text) == "nextstation" && applied.changed == 4, kName, "the start disk leaves the machine as it was");
  const prvsly::AppliedConfig again = admin::ApplyStartDisk(applied.text, "/disks/openstep-4.2.dd");
  Check(admin::DiskBooted(Read(again.text)) == "openstep-4.2.dd" && again.changed == 1, kName, "another start disk takes the first one's place");
}

void TestMatching() {
  Check(Matching(Written("[System]\n", "nextstation-color")) == "nextstation-color", kName, "a file written from the catalogue is recognized");
  const std::string nitro = Written("[System]\n", "nextcube-turbo-nitro");
  Check(admin::DescribeFile(Read(nitro)).machine.model == "NeXTcube" && Matching(nitro) == "nextcube-turbo-nitro", kName,
        "a Nitro is told apart from the machine it is named after");
  std::string changed = Written("[System]\n", "nextcube-turbo");
  changed.replace(changed.find("nMemoryBankSize0 = 32"), std::string_view("nMemoryBankSize0 = 32").size(), "nMemoryBankSize0 = 8");
  Check(Matching(changed) == "<none>", kName, "a machine somebody put together is none of them");
  bool without_bus = true;
  for (const admin::CatalogueMachine &entry : admin::kCatalogue) {
    std::string text;
    std::string_view section;
    for (const prvsly::Setting &setting : admin::WrittenFor(admin::Settle(entry.machine)).entries) {
      if (setting.section != section) {
        section = setting.section;
        text += "[" + std::string(section) + "]\n";
      }
      if (setting.key != "bADB") {
        text += std::string(setting.key) + " = " + setting.value + "\n";
      }
    }
    without_bus = without_bus && Matching(text) == entry.identifier;
  }
  Check(without_bus, kName, "a file that names no bus is still its machine");
  Check(Matching("[System]\nnMachineType = 2\n") == "<none>" && Matching(" ") == "<none>", kName,
        "a file missing a key is none of them");
  const std::string padded = "[System]\nnMachineType =   1  \n" + Written("", "nextcube").substr(std::string_view("\n[System]\nnMachineType = 1\n").size());
  std::string below = Written("[System]\n", "nextcube");
  below.replace(below.find("nMachineType = 1\n"), std::string_view("nMachineType = 1\n").size(), "nMachineType =\n  1\n");
  Check(Matching(padded) == "nextcube" && Matching(below) == "nextcube", kName,
        "a value is compared without the blanks around it, one on the line below its key too");
  std::vector<admin::SettledMachine> twice = Catalogue();
  twice.push_back(admin::Settle(admin::FindMachine("nextcube")->machine));
  Check(admin::MatchFile(Read(Written("", "nextcube")), twice) == 1, kName, "the first machine a file holds is the one named");
  const admin::FileDescription read = admin::DescribeFile(Read(Written(kPlainStation, "nextstation-turbo-color")));
  const admin::MachineDescription catalogue = admin::Describe(admin::SettingsOf(admin::Settle(admin::FindMachine("nextstation-turbo-color")->machine)));
  Check(read.machine.kind == catalogue.kind && read.machine.model == catalogue.model && read.machine.turbo == catalogue.turbo &&
            read.machine.colour == catalogue.colour && read.machine.mhz == catalogue.mhz && read.machine.banks == catalogue.banks &&
            read.machine.cpu == catalogue.cpu && read.machine.rtc == catalogue.rtc && read.machine.nbic == catalogue.nbic &&
            read.machine.dimension == catalogue.dimension && read.machine.memory_mb == catalogue.memory_mb,
        kName, "the catalogue and the file describe a machine the same way");
}

void TestParsing() {
  const Settings continued = Read("[System]\nkey = first\n  second\n\n  third\n\nother = x\n");
  Check(Value(continued, "System", "key") == "first\nsecond\n\nthird" && Value(continued, "System", "other") == "x", kName,
        "an indented line continues a value, a blank line inside it is kept, and the blanks at its end are not");
  Check(Value(Read("[System]\nkey = first\n# note\n  second\n"), "System", "key") == "first\nsecond", kName,
        "a comment inside a continued value is left out");
  const Settings colon = Read("[System]\nkey: value\nb = c: d\nc : = x\n");
  Check(Value(colon, "System", "key") == "value" && Value(colon, "System", "b") == "c: d" && Value(colon, "System", "c") == "= x", kName,
        "a key ends at the first = or :");
  const Settings defaults = Read("[DEFAULT]\nbTurbo = TRUE\n[System]\nnMachineType = 2\n[Dimension]\n");
  Check(defaults.sections == std::vector<std::string_view>{"System", "Dimension"} && Value(defaults, "System", "bTurbo") == "TRUE" &&
            Value(defaults, "Dimension", "bTurbo") == "TRUE" && admin::DescribeFile(defaults).machine.turbo,
        kName, "a DEFAULT section stands in for every section's missing keys and is no section of its own");
  const Settings headers = Read("[System] trailing\nkey = 1\n[a]b]\nk = v\n");
  Check(headers.sections == std::vector<std::string_view>{"System", "a]b"} && Value(headers, "a]b", "k") == "v", kName,
        "a header's name runs from the first [ to the last ]");
  const Settings indented = Read("[System]\n  key = 1\n  other = 2\n");
  Check(Value(indented, "System", "key") == "1" && Value(indented, "System", "other") == "2", kName,
        "keys indented alike are keys of their own");
  const Settings swallowed = Read("[System]\nkey = 1\n  [Memory]\nx = 2\n");
  Check(Value(swallowed, "System", "key") == "1\n[Memory]" && Value(swallowed, "System", "x") == "2" && swallowed.sections.size() == 1,
        kName, "an indented header continues the value above it");
  const Settings crlf = Read("[System]\r\nkey = 1\r\n\r\nother = 2\r\n");
  const Settings cr = Read("[System]\rkey = 1\rother = 2");
  Check(Value(crlf, "System", "key") == "1" && Value(crlf, "System", "other") == "2" && Value(cr, "System", "other") == "2", kName,
        "a line ends at \\r\\n or \\r as well");
  const Settings spaced = Read("[System]\n  spaced key   =   spaced value  \nempty =\nother=\nKey = 1\nkey = 2\n; c\n  ; c\nlast = 1 ; kept\n");
  Check(Value(spaced, "System", "spaced key") == "spaced value" && Value(spaced, "System", "empty").empty() &&
            Value(spaced, "System", "other").empty() && Value(spaced, "System", "Key") == "1" && Value(spaced, "System", "key") == "2" &&
            Value(spaced, "System", "last") == "1 ; kept",
        kName, "keys keep their case and inner blanks, values may be empty, and a comment is a whole line");
}

void TestProblems() {
  const auto problem = [](std::string_view text) { return prvsly::ParseConfig(text).problem; };
  constexpr char kDiskImage[] = "\x00\x01 this is a disk image, not a config";
  Check(problem("key = 1\n[System]\n") == ConfigProblem::kNoSectionHeader && problem("[]\n") == ConfigProblem::kNoSectionHeader &&
            problem(std::string_view(kDiskImage, sizeof(kDiskImage) - 1)) == ConfigProblem::kNoSectionHeader &&
            problem("\xEF\xBB\xBF[System]\n") == ConfigProblem::kNoSectionHeader,
        kName, "something that is not a configuration is refused, a byte order mark too");
  Check(problem("[System]\na = 1\n[System]\nb = 2\n") == ConfigProblem::kDuplicateSection &&
            problem("[System]\na = 1\na = 2\n") == ConfigProblem::kDuplicateKey &&
            problem("[DEFAULT]\na = 1\n[DEFAULT]\na = 2\n") == ConfigProblem::kDuplicateKey,
        kName, "a section or a key that stands twice is refused");
  Check(problem("[System]\njust words\n") == ConfigProblem::kNoKey && problem("[System]\n= 1\n") == ConfigProblem::kNoKey, kName,
        "a line without a key is refused");
  const prvsly::ConfigRead refused = prvsly::ParseConfig("[System]\n\na = 1\na = 2\n");
  Check(!refused.settings && refused.line == 4 && !prvsly::ConfigProblemText(refused.problem).empty(), kName,
        "a refusal names its line and says why");
  Check(prvsly::ParseConfig("[System]\r\na = 1\r\na = 2\r\n").line == 3 && prvsly::ParseConfig("[System]\ra = 1\ra = 2").line == 3, kName,
        "a line ending in \\r\\n is one line, and so is one ending in \\r");
  const prvsly::ConfigRead read = prvsly::ParseConfig("");
  Check(read.settings && read.settings->sections.empty() && read.problem == ConfigProblem::kNone && read.line == 0 &&
            prvsly::ConfigProblemText(ConfigProblem::kNone).empty(),
        kName, "an empty text is a configuration with nothing in it");
}

}  // namespace

int main() {
  TestReadingAFile();
  TestDisks();
  TestStartDisk();
  TestMatching();
  TestParsing();
  TestProblems();
  return prvsly::test::Finish();
}
