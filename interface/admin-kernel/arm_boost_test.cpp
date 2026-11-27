/**
 * @file arm_boost_test.cpp
 * @brief Tests which boards boost (`BoardCanBoost()`), against the revision codes Raspberry Pi lists, and how `config.txt`'s boost line is read and turned in place (`arm_boost.hpp`).
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-kernel/arm_boost.hpp"
#include "interface/admin-kernel/memory_config_files.hpp"

#include <array>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::ArmBoostLineEdit;
using prvsly::admin::ArmBoostOf;
using prvsly::admin::ArmBoostSwitch;
using prvsly::admin::BoardCanBoost;
using prvsly::admin::ConfigEdit;
using prvsly::admin::kArmBoostLineOff;
using prvsly::admin::kArmBoostLineOn;
using prvsly::admin::kCardSectorBytes;
using prvsly::admin::kConfigPath;
using prvsly::admin::MemoryConfigFiles;
using prvsly::test::Check;

constexpr const char *kName = "arm boost";

/// Pi 4 B revisions 1.4 and 1.5 and the Pi 400, from Raspberry Pi's table of revision codes in use (`raspberry-pi/revision-codes.adoc`).
constexpr std::array<std::uint32_t, 7> kBoosting{0xb03114, 0xc03114, 0xd03114, 0xb03115, 0xc03115, 0xd03115, 0xc03130};

/// Pi 4 B revisions 1.1 and 1.2, the CM4, the Pi 5, the Pi 500 and the CM5, from the same table, and the old-style code `0x0010` of a Pi 1 B+.
constexpr std::array<std::uint32_t, 13> kNotBoosting{0xa03111, 0xb03111, 0xc03111, 0xb03112, 0xc03112, 0xa03140, 0xb03140,
                                                     0xc03140, 0xd03140, 0xd04170, 0xd04190, 0xb04180, 0x0010};

void TestWhichBoardsBoost() {
  bool all = true;
  for (const std::uint32_t code : kBoosting) {
    all = all && BoardCanBoost(code);
  }
  Check(all, kName, "a Pi 4 B of revision 1.4 or 1.5 and a Pi 400 boost");
  bool none = true;
  for (const std::uint32_t code : kNotBoosting) {
    none = none && !BoardCanBoost(code);
  }
  Check(none, kName, "an older Pi 4 B, a Compute Module, a Pi 5 or 500, and an old-style code do not");
  Check(BoardCanBoost(0xc03116) && BoardCanBoost(0xe03130), kName, "a later Pi 4 B revision, and a Pi 400 of another size, boost as well");
  Check(!BoardCanBoost(0xc03114 & ~prvsly::admin::kRevisionNewStyleBit), kName, "without the new-style bit the fields mean nothing");
}

void TestWhatTheLineSays() {
  Check(ArmBoostOf("[pi4]\narm_boost=1\n[all]\n") == true && ArmBoostOf("[pi4]\r\narm_boost=0\r\n") == false, kName,
        "the line in [pi4] says on or off, also with the line ends Windows writes");
  Check(!ArmBoostOf("[all]\narm_boost=1\n").has_value() && !ArmBoostOf("[pi4]\n#arm_boost=1\n").has_value() && !ArmBoostOf("").has_value(), kName,
        "a line outside [pi4], one commented out, and none at all say nothing");
  Check(ArmBoostOf("[pi4]\narm_boost=1\n[pi5]\narm_boost=0\n") == true, kName, "a line in another section does not count");
  Check(ArmBoostOf("[pi4]\narm_boost=1\n[all]\n[pi4]\narm_boost=0\n") == false, kName, "of two, the later one counts, as the firmware reads the file in order");
  Check(kArmBoostLineOn.size() == kArmBoostLineOff.size(), kName, "both forms are as long, so one overwrites the other in place");
}

void TestTheLineIsTurnedInPlace() {
  const std::string config = "[pi4]\r\nkernel=previously-pi4.img\r\n" + std::string(kArmBoostLineOn) + "\r\n[all]\n";
  const std::optional<ConfigEdit> off = ArmBoostLineEdit(config, false);
  Check(off && off->offset == config.find(kArmBoostLineOn) && off->bytes == kArmBoostLineOff, kName, "turning it off overwrites the line where it stands");
  std::string edited = config;
  edited.replace(off->offset, off->bytes.size(), off->bytes);
  Check(ArmBoostOf(edited) == false && edited.size() == config.size(), kName, "and then config.txt says off, at its old length");
  const std::optional<ConfigEdit> on = ArmBoostLineEdit(edited, true);
  Check(on && on->offset == off->offset && on->bytes == kArmBoostLineOn, kName, "turning it on overwrites the same place again");
  Check(!ArmBoostLineEdit(config, true).has_value() && !ArmBoostLineEdit("[all]\narm_boost=1\n", false).has_value(), kName,
        "a line already turned, or none in [pi4], has nothing to overwrite");
  const std::string across = "[pi4]\n" + std::string(kCardSectorBytes - 10, '#') + "\n" + std::string(kArmBoostLineOn) + "\n";
  Check(!ArmBoostLineEdit(across, false).has_value(), kName, "a line across two sectors of the card is not turned, since a power cut could leave it half old");
}

/// The release's `config.txt`, from the tree's root, where the host tests run.
constexpr const char *kReleaseConfigPath = "card/config.txt";

/**
 * @brief The release's `config.txt`.
 * @return Its text; empty if it cannot be read.
 */
std::string ReleaseConfig() {
  std::ifstream file(kReleaseConfigPath, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

void TestTheReleaseBoosts() {
  const std::string release = ReleaseConfig();
  Check(!release.empty() && ArmBoostOf(release) == true, kName, "the config.txt the release ships turns the boost on");
  Check(ArmBoostLineEdit(release, false).has_value(), kName, "and its line can be turned off in place");
}

void TestTheSwitchOnACard() {
  MemoryConfigFiles card;
  ArmBoostSwitch boost(card);
  Check(!boost.State().has_value() && !boost.Turn(true), kName, "without a config.txt the switch reads nothing and turns nothing");
  const std::string release = ReleaseConfig();
  card.files.emplace(std::string(kConfigPath), release);
  Check(boost.State() == true && boost.Turn(true) && card.Config() == release, kName, "on the release's card it reads on, and turning it on changes nothing");
  Check(boost.Turn(false) && boost.State() == false && card.Config().size() == release.size(), kName, "turned off it reads off, at the file's old length");
  Check(boost.Turn(true) && card.Config() == release, kName, "turned on again it is the release's file, byte for byte");
  card.write_fails = true;
  Check(!boost.Turn(false) && boost.State() == true, kName, "a card that refuses the write keeps the line as it was");
  card.write_fails = false;
  card.files[std::string(kConfigPath)] = "[all]\narm_boost=1\n";
  Check(!boost.State().has_value() && !boost.Turn(false), kName, "a config.txt without the line in [pi4] is not turned");
}

}  // namespace

int main() {
  TestWhichBoardsBoost();
  TestWhatTheLineSays();
  TestTheLineIsTurnedInPlace();
  TestTheReleaseBoosts();
  TestTheSwitchOnACard();
  return prvsly::test::Finish();
}
