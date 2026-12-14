/**
 * @file prefix_switch_test.cpp
 * @brief Tests what `config.txt`'s switch (`prefix_switch.hpp`) answers and refuses: a file it cannot read, a file without the prefix line, a prefix no install made, a line across two sectors.
 *
 * Whole installs are `kernel_install_test.cpp`; here the card is only
 * `config.txt`, in memory.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-kernel/kernel_place.hpp"
#include "interface/admin-kernel/memory_config_files.hpp"
#include "interface/admin-kernel/prefix_switch.hpp"

#include <string>

namespace {

using prvsly::admin::kCardSectorBytes;
using prvsly::admin::kConfigPath;
using prvsly::admin::kPrefixLineOff;
using prvsly::admin::kPrefixLineOn;
using prvsly::admin::PrefixState;
using prvsly::admin::PrefixSwitch;
using prvsly::test::Check;
using MemoryConfig = prvsly::admin::MemoryConfigFiles;

constexpr const char *kName = "prefix switch";

void TestACardWithoutConfigTxt() {
  MemoryConfig card;
  PrefixSwitch prefix(card);
  Check(prefix.State() == PrefixState::kUnreadable && !prefix.Ready() && !prefix.Name() && !prefix.Unname(), kName,
        "without a config.txt it cannot be read, has no layout, and the switch turns nothing either way");
}

void TestTheLineIsTurnedBothWays() {
  MemoryConfig card;
  const std::string config = "[all]\n" + std::string(kPrefixLineOff) + "\ncmdline=/cmdline.txt\n";
  card.files.emplace(std::string(kConfigPath), config);
  PrefixSwitch prefix(card);
  Check(prefix.Ready() && prefix.State() == PrefixState::kNone && prefix.Unname(), kName, "with the line off it has the layout and names none");
  Check(prefix.Name() && prefix.State() == PrefixState::kKernelFolder && prefix.Ready() && prefix.Name(), kName,
        "turned on it names kernel/, still has the layout, and naming it again changes nothing");
  Check(prefix.Unname() && card.Config() == config, kName, "turned off again it is the file it was, byte for byte");
}

void TestACardWithoutTheLineIsNotChanged() {
  MemoryConfig card;
  const std::string config = "kernel=previously-pi4.img\nhdmi_mode=4\n";
  card.files.emplace(std::string(kConfigPath), config);
  PrefixSwitch prefix(card);
  Check(!prefix.Ready() && !prefix.Name() && card.Config() == config, kName, "a config.txt without the prefix line has no layout, is not named, and stays as it was");
}

void TestAPrefixNoInstallMade() {
  MemoryConfig card;
  card.files.emplace(std::string(kConfigPath), "os_prefix=boot/\n");
  PrefixSwitch prefix(card);
  Check(prefix.State() == PrefixState::kOther && !prefix.Ready() && !prefix.Unname(), kName, "a prefix other than kernel/ is not ours to turn off");
  card.files[std::string(kConfigPath)] = std::string(kPrefixLineOn) + "\n";
  Check(prefix.State() == PrefixState::kKernelFolder && prefix.Name(), kName, "a config.txt that names kernel/ already is named");
}

void TestGeneration() {
  MemoryConfig card;
  const std::string config = "start_file=pv000123/start4.elf\nfixup_file=pv000123/fixup4.dat\nos_prefix=pv000123/a/\n";
  auto &text = card.files[std::string(kConfigPath)];
  text = config;
  PrefixSwitch prefix(card);
  Check(prefix.Ready() && prefix.State() == PrefixState::kNone && prefix.Unname() && prefix.Name() && prefix.Name() &&
            text.ends_with("pv000123/b/\n") && prefix.Unname() && text == config, kName, "kernel uploads switch one byte within the same firmware generation");
  for (const auto name : {"pv000124/a/", "pv000123/c/", "pv00012./a/", "pv000123/a/\nos_prefix=pv000123/b/"}) {
    text = config.substr(0, config.find("pv000123/a/")) + name + "\n";
    Check(!prefix.Ready(), kName, "unrelated or ambiguous generation paths do not grant writes");
  }
}

void TestALineAcrossTwoSectors() {
  // A comment line of one sector's bytes but the last, so the prefix line starts in the first sector and ends in the second.
  MemoryConfig card;
  const std::string config = std::string(kCardSectorBytes - 2, '#') + "\n" + std::string(kPrefixLineOff) + "\n";
  card.files.emplace(std::string(kConfigPath), config);
  PrefixSwitch prefix(card);
  Check(!prefix.Ready() && !prefix.Name() && card.Config() == config, kName, "a prefix line across two sectors has no layout, is not turned on, and config.txt stays as it was");
}

}  // namespace

int main() {
  TestACardWithoutConfigTxt();
  TestTheLineIsTurnedBothWays();
  TestACardWithoutTheLineIsNotChanged();
  TestAPrefixNoInstallMade();
  TestGeneration();
  TestALineAcrossTwoSectors();
  return prvsly::test::Finish();
}
