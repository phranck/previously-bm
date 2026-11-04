/**
 * @file kernel_place_test.cpp
 * @brief Tests how a new kernel takes the old one's place (`kernel_place.hpp`): which kernel the firmware starts in every state the card passes through, a power cut after every step, a kernel that does not verify, and a card that lacks the layout or whose prefix folder is not ready.
 *
 * The card is a fake that keeps its files in memory. It can lose its power
 * after a number of steps: every step after that changes nothing, as a card
 * that was switched off. The firmware is `FakeCard::Started()`: with
 * `config.txt` naming the prefix, the kernel in the prefix folder or none,
 * else the one in the card's root. A card whose `config.txt` lacks the layout,
 * or whose folder lacks the device trees, takes no kernel.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-crypto/sha256.hpp"
#include "interface/admin-kernel/kernel_place.hpp"

#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::BootedSlot;
using prvsly::admin::CardConfigReady;
using prvsly::admin::ConfigEdit;
using prvsly::admin::EditInOneSector;
using prvsly::admin::kCardSectorBytes;
using prvsly::admin::kPrefixLineOff;
using prvsly::admin::kPrefixLineOn;
using prvsly::admin::PrefixLineEdit;
using prvsly::admin::PrefixState;
using prvsly::admin::KernelFiles;
using prvsly::admin::KernelPaths;
using prvsly::admin::KernelSlot;
using prvsly::admin::KernelStartable;
using prvsly::admin::KernelSwitch;
using prvsly::admin::OsPrefixOf;
using prvsly::admin::PutKernelInPlace;
using prvsly::admin::TargetSlot;
using prvsly::crypto::Sha256Digest;
using prvsly::test::Check;

constexpr const char *kName = "kernel place";
/// The paths the tests replace the kernel with, as the Pi 5 has them.
constexpr KernelPaths kPaths{.root = "/previously-pi5.img",
                             .root_incoming = "/previously-pi5.img.new",
                             .preferred = "/kernel/previously-pi5.img",
                             .preferred_incoming = "/kernel/previously-pi5.img.new"};
/// What the old kernel holds.
constexpr std::string_view kOld = "the old kernel";
/// What the new kernel holds.
constexpr std::string_view kNew = "the new kernel";
/// A step count larger than any replacement takes, so the power stays on.
constexpr int kPowerStays = 100;

/**
 * @brief The digest of a text.
 * @param text Any text.
 * @return Its SHA-256.
 */
Sha256Digest DigestOf(std::string_view text) {
  prvsly::crypto::Sha256 hash;
  hash.Update(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t *>(text.data()), text.size()));  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): text as bytes
  return hash.Finish();
}

/** @brief A card in memory that can lose its power. */
class FakeCard final : public KernelFiles {
public:
  std::map<std::string, std::string, std::less<>> files;  ///< The files by path; none at the start.
  bool prefix_named = true;                                ///< Whether `config.txt` names the prefix; `true` by default.
  bool trees_ready = true;                                 ///< Whether the prefix folder holds the device trees; `true` by default.
  bool config_ready = true;                                ///< Whether `config.txt` has the layout an install needs (`CardConfigReady()`); `true` by default.
  int steps_left = kPowerStays;                            ///< The steps that still change the card; after them it has lost its power.

  /** @brief Whether a file is there. @param path The path. @return `true` if `files` holds it. */
  bool Exists(std::string_view path) override { return files.contains(path); }

  /**
   * @brief Moves a file onto a name that is not taken, as FatFs does, while the power lasts.
   * @param from The file's path. @param to Its new path.
   * @return `false` for a missing @p from, a taken @p to, or a card without power.
   */
  bool Rename(std::string_view from, std::string_view to) override {
    const auto found = files.find(from);
    if (!Step() || found == files.end() || files.contains(to)) {
      return false;
    }
    std::string content = found->second;
    files.erase(found);
    files.emplace(std::string(to), std::move(content));
    return true;
  }

  /** @brief Removes a file while the power lasts. @param path The path. @return `true` once it is gone, also if it was not there; `false` without power. */
  bool Remove(std::string_view path) override {
    if (!Step()) {
      return false;
    }
    const auto found = files.find(path);
    if (found != files.end()) {
      files.erase(found);
    }
    return true;
  }

  /** @brief The digest of a file. @param path The path. @return Its SHA-256; `std::nullopt` if it is not there. */
  std::optional<Sha256Digest> Digest(std::string_view path) override {
    const auto found = files.find(path);
    return found == files.end() ? std::nullopt : std::optional<Sha256Digest>{DigestOf(found->second)};
  }

  /** @brief What `config.txt` names. @return `PrefixState::kKernelFolder` if `prefix_named`, `PrefixState::kNone` otherwise. */
  PrefixState Prefix() override { return prefix_named ? PrefixState::kKernelFolder : PrefixState::kNone; }

  /** @brief Whether the prefix folder holds the device trees. @return `trees_ready`. */
  bool DeviceTreesReady() override { return trees_ready; }

  /** @brief Whether `config.txt` has the layout an install needs. @return `config_ready`. */
  bool ConfigReady() override { return config_ready; }

  /** @brief Names the prefix in `config.txt` while the power lasts. @return `true` once it does. */
  bool NamePrefix() override {
    if (!prefix_named && Step()) {
      prefix_named = true;
    }
    return prefix_named;
  }

  /** @brief Turns the prefix off in `config.txt` while the power lasts. @return `true` once it names none. */
  bool UnnamePrefix() override {
    if (prefix_named && Step()) {
      prefix_named = false;
    }
    return !prefix_named;
  }

  /** @brief What a path holds. @param path The path. @return Its content; empty if there is no such file. */
  [[nodiscard]] std::string At(std::string_view path) const {
    const auto found = files.find(path);
    return found == files.end() ? std::string{} : found->second;
  }

  /**
   * @brief What the firmware starts from this card, as next4 showed it does.
   *
   * With `config.txt` naming the prefix it loads the kernel in the prefix
   * folder, and with none there it starts nothing: it does not fall back to
   * the root's (the second install of check 2 on next4 at `a66ac5c`). Without
   * a prefix named it starts the root's kernel, the name `kernel=` gives.
   *
   * @return The content of that kernel; empty if there is none, and then the Pi does not start.
   */
  [[nodiscard]] std::string Started() const { return At(prefix_named ? kPaths.preferred : kPaths.root); }

private:
  /** @brief Counts one step that changes the card. @return `false` once the power is gone. */
  bool Step() { return steps_left-- > 0; }
};

/**
 * @brief A card that runs the old kernel from a slot, with the new one written whole beside the other slot.
 * @param card The card, empty.
 * @param booted Where the old kernel is.
 */
void PutOldAndNew(FakeCard &card, KernelSlot booted) {
  const bool from_root = booted == KernelSlot::kRoot;
  card.prefix_named = !from_root;
  card.files.emplace(std::string(from_root ? kPaths.root : kPaths.preferred), std::string(kOld));
  card.files.emplace(std::string(from_root ? kPaths.preferred_incoming : kPaths.root_incoming), std::string(kNew));
}

void TestTheFirmwaresRule() {
  FakeCard card;
  card.prefix_named = false;
  card.files.emplace(std::string(kPaths.root), std::string(kOld));
  card.files.emplace(std::string(kPaths.preferred), "a kernel left in the folder");
  Check(BootedSlot(card, kPaths) == KernelSlot::kRoot && TargetSlot(card, kPaths) == KernelSlot::kPreferred && card.Started() == kOld, kName,
        "with config.txt naming no prefix the root's kernel starts, whatever the folder holds, and a new kernel goes to the folder");
  card.prefix_named = true;
  Check(BootedSlot(card, kPaths) == KernelSlot::kPreferred && TargetSlot(card, kPaths) == KernelSlot::kRoot, kName,
        "with the prefix named the folder's kernel starts, and the next one goes to the root");
}

void TestTheNewKernelBeingWrittenStartsTheOld() {
  FakeCard card;
  card.prefix_named = false;
  card.files.emplace(std::string(kPaths.root), std::string(kOld));
  card.files.emplace(std::string(kPaths.preferred_incoming), "the new ker");
  Check(card.Started() == kOld, kName, "while the new kernel is written under a name of its own, the old one starts");
  Check(!PutKernelInPlace(card, kPaths, KernelSlot::kPreferred, DigestOf(kNew)), kName, "a new kernel whose digest is not the one sent is not put in place");
  Check(card.Started() == kOld && !card.Exists(kPaths.preferred_incoming), kName, "the old kernel still starts, and the broken one is removed");
}

void TestAVerifiedKernelNotYetSwitchedStartsTheOld() {
  FakeCard card;
  PutOldAndNew(card, KernelSlot::kRoot);
  card.steps_left = 1;  // The power goes after the stale slot is cleared, before the switch.
  Check(!PutKernelInPlace(card, kPaths, KernelSlot::kPreferred, DigestOf(kNew)), kName, "a replacement cut off before its switch fails");
  Check(card.Started() == kOld && card.At(kPaths.preferred_incoming) == kNew, kName, "and the old kernel starts, the new one waiting beside it");
}

void TestTheSwitchedKernelStartsWithTheOldStillThere() {
  FakeCard card;
  PutOldAndNew(card, KernelSlot::kRoot);
  card.steps_left = 3;  // The power goes after the switch, naming the prefix, before the old kernel is removed.
  static_cast<void>(PutKernelInPlace(card, kPaths, KernelSlot::kPreferred, DigestOf(kNew)));
  Check(card.Started() == kNew && card.At(kPaths.root) == kOld, kName, "once switched the new kernel starts, and the old one is still on the card");
}

void TestTheOldKernelIsRemovedLast() {
  FakeCard card;
  PutOldAndNew(card, KernelSlot::kRoot);
  Check(static_cast<bool>(PutKernelInPlace(card, kPaths, KernelSlot::kPreferred, DigestOf(kNew))), kName, "a new kernel takes the old one's place");
  Check(card.Started() == kNew && !card.Exists(kPaths.root) && !card.Exists(kPaths.preferred_incoming), kName,
        "the new kernel starts, and the old one is removed after the switch");
}

void TestTheNext4CardDoesNotStart() {
  // next4 after check 2 at a66ac5c: config.txt ends with os_prefix=kernel/, kernel/ holds only the device trees, the root holds the kernel.
  FakeCard card;
  card.files.emplace(std::string(kPaths.root), std::string(kNew));
  Check(card.Started().empty(), kName, "the next4 card starts no kernel: the prefix names a folder without one");
  Check(!KernelStartable(card, kPaths, std::nullopt) && !KernelStartable(card, kPaths, DigestOf(kNew)), kName,
        "so a restart is refused on it, whatever kernel the root holds");
  card.prefix_named = false;
  Check(KernelStartable(card, kPaths, DigestOf(kNew)) && !KernelStartable(card, kPaths, DigestOf(kOld)), kName,
        "with the prefix turned off the root's kernel starts, and only the one expected lets the restart go ahead");
}

void TestASwitchBackToTheRootNamesNoPrefix() {
  FakeCard card;
  PutOldAndNew(card, KernelSlot::kPreferred);
  Check(static_cast<bool>(PutKernelInPlace(card, kPaths, KernelSlot::kRoot, DigestOf(kNew))), kName, "a new kernel goes back into the root");
  Check(!card.prefix_named || card.Exists(kPaths.preferred), kName, "after it config.txt names no os_prefix that points at a folder without a kernel");
  Check(card.Started() == kNew && card.At(kPaths.root) == kNew, kName, "and the firmware starts the root's kernel, the one kernel= names without a prefix");
}

void TestEveryStepTheOtherWayRound() {
  // Clearing the root, the rename, turning the prefix off (the switch), removing the old kernel.
  for (int steps = 0; steps <= 4; ++steps) {
    FakeCard card;
    PutOldAndNew(card, KernelSlot::kPreferred);
    card.steps_left = steps;
    const bool placed = static_cast<bool>(PutKernelInPlace(card, kPaths, KernelSlot::kRoot, DigestOf(kNew)));
    const std::string started = card.Started();
    Check(started == kOld || started == kNew, kName, "from the prefix folder to the root, a power cut after any step leaves a whole kernel that starts");
    Check(placed == (started == kNew), kName, "and the replacement says it is done exactly when the new kernel starts");
  }
  FakeCard card;
  PutOldAndNew(card, KernelSlot::kPreferred);
  card.files.emplace(std::string(kPaths.root), "a kernel left in the root");
  Check(PutKernelInPlace(card, kPaths, KernelSlot::kRoot, DigestOf(kNew)) && card.Started() == kNew && !card.Exists(kPaths.preferred), kName,
        "a kernel left in the root, which does not start, makes room for the new one, and the switch removes the old one");
}

void TestACardWithoutTheLayoutTakesNoKernel() {
  FakeCard card;
  PutOldAndNew(card, KernelSlot::kRoot);
  card.config_ready = false;
  Check(!PutKernelInPlace(card, kPaths, KernelSlot::kPreferred, DigestOf(kNew)), kName, "a card whose config.txt lacks the layout takes no kernel");
  Check(card.Started() == kOld && !card.prefix_named && card.files.size() == 1 && card.At(kPaths.root) == kOld, kName,
        "the kernel sent is removed, and nothing else on the card changes");
  FakeCard bare;
  PutOldAndNew(bare, KernelSlot::kRoot);
  bare.trees_ready = false;
  Check(!PutKernelInPlace(bare, kPaths, KernelSlot::kPreferred, DigestOf(kNew)) && bare.Started() == kOld && !bare.prefix_named && !bare.trees_ready, kName,
        "a card whose kernel/ lacks the device trees takes no kernel there, and none are copied");
  FakeCard into_root;
  PutOldAndNew(into_root, KernelSlot::kPreferred);
  into_root.trees_ready = false;
  Check(static_cast<bool>(PutKernelInPlace(into_root, kPaths, KernelSlot::kRoot, DigestOf(kNew))) && into_root.Started() == kNew, kName,
        "a kernel for the root needs no device trees in kernel/");
}

void TestWhatConfigTxtNames() {
  Check(OsPrefixOf("[pi5]\nos_prefix=kernel/\nkernel=previously-pi5.img\n") == "kernel/", kName, "config.txt's os_prefix line names its folder");
  Check(OsPrefixOf("[pi4]\r\nos_prefix=kernel/\r\n") == "kernel/", kName, "also with the line ends Windows writes");
  Check(!OsPrefixOf("kernel=previously-pi5.img\n#os_prefix=kernel/\n").has_value() && !OsPrefixOf("").has_value(), kName,
        "a config.txt without one, or with one commented out, names none");
  Check(OsPrefixOf("os_prefix=old/\nos_prefix=kernel/").value_or("") == "kernel/", kName, "of two, the later one counts, as the firmware reads the file in order");
  Check(OsPrefixOf(kPrefixLineOn) == "kernel/" && !OsPrefixOf(kPrefixLineOff).has_value() && kPrefixLineOn.size() == kPrefixLineOff.size(), kName,
        "the prefix line turned on names the folder, turned off names none, and both are as long, so one overwrites the other in place");
}

void TestThePrefixLineIsTurnedInPlace() {
  const std::string config = "[all]\r\n" + std::string(kPrefixLineOn) + "\r\ncmdline=/cmdline.txt\n";
  const std::optional<ConfigEdit> off = PrefixLineEdit(config, false);
  Check(off && off->offset == std::string_view("[all]\r\n").size() && off->bytes == kPrefixLineOff, kName, "turning it off overwrites the line where it stands");
  std::string edited = config;
  edited.replace(off->offset, off->bytes.size(), off->bytes);
  Check(!OsPrefixOf(edited).has_value() && edited.size() == config.size(), kName, "and then config.txt names no prefix, at its old length");
  const std::optional<ConfigEdit> on = PrefixLineEdit(edited, true);
  Check(on && on->offset == off->offset && on->bytes == kPrefixLineOn, kName, "turning it on overwrites the same place again");
  Check(!PrefixLineEdit("kernel=previously-pi5.img\n", true).has_value() && !PrefixLineEdit(config, true).has_value(), kName,
        "a config.txt without the line, or with it already on, has nothing to overwrite");
}

void TestALineAcrossTwoSectorsIsNotTurned() {
  Check(EditInOneSector({.offset = 0, .bytes = kPrefixLineOn}) && EditInOneSector({.offset = kCardSectorBytes - kPrefixLineOn.size(), .bytes = kPrefixLineOn}), kName,
        "a line within one sector is written by one write of the card, so a power cut leaves it whole, the old or the new");
  Check(!EditInOneSector({.offset = kCardSectorBytes - kPrefixLineOn.size() + 1, .bytes = kPrefixLineOn}) &&
            !EditInOneSector({.offset = (2 * kCardSectorBytes) - 1, .bytes = kPrefixLineOff}),
        kName, "a line across two sectors could be cut half old, half new, such as os_prefix=kernell, so it is not turned in place");
}

/// The release's `config.txt`, from the tree's root, where the host tests run.
constexpr const char *kReleaseConfigPath = "sdcard/config.txt";

void TestWhatACardsConfigTxtHolds() {
  std::ifstream file(kReleaseConfigPath, std::ios::binary);
  const std::string release{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
  Check(!release.empty() && CardConfigReady(release), kName, "the config.txt the release ships has the layout an install needs");
  std::string on = release;
  on.replace(on.find(kPrefixLineOff), kPrefixLineOff.size(), kPrefixLineOn);
  Check(CardConfigReady(on), kName, "so has it with its prefix line on");
  std::string without = release;
  without.erase(without.find(kPrefixLineOff), kPrefixLineOff.size() + 1);
  Check(!CardConfigReady(without), kName, "a config.txt without the prefix line has not");
  Check(!CardConfigReady(release + std::string(kPrefixLineOn) + "\n"), kName, "nor one with a second prefix line");
  Check(!CardConfigReady("[all]\nos_prefix=boot/\n") && !CardConfigReady("[all]\n#os_prefix=boot\n"), kName, "nor one whose prefix line names another folder");
  Check(CardConfigReady("[all]\r\n" + std::string(kPrefixLineOff) + "\r\n"), kName, "the line ends Windows writes count as line ends");
  Check(!CardConfigReady(std::string(kCardSectorBytes - 2, '#') + "\n" + std::string(kPrefixLineOff) + "\n"), kName,
        "nor one whose prefix line lies across two sectors, which cannot be turned in place");
}

void TestTheSwitchAnInstallMade() {
  FakeCard named;
  PutOldAndNew(named, KernelSlot::kRoot);
  Check(PutKernelInPlace(named, kPaths, KernelSlot::kPreferred, DigestOf(kNew)).made == KernelSwitch::kNamedPrefix, kName,
        "into the prefix folder, the switch is naming the prefix in config.txt, after the kernel is there");
  FakeCard unnamed;
  PutOldAndNew(unnamed, KernelSlot::kPreferred);
  Check(PutKernelInPlace(unnamed, kPaths, KernelSlot::kRoot, DigestOf(kNew)).made == KernelSwitch::kUnnamedPrefix, kName,
        "into the root, the switch is turning the prefix off in config.txt, before the folder's kernel goes");
  FakeCard broken;
  PutOldAndNew(broken, KernelSlot::kRoot);
  Check(PutKernelInPlace(broken, kPaths, KernelSlot::kPreferred, DigestOf(kOld)).made == KernelSwitch::kNone, kName, "a kernel that does not verify makes no switch");
}

}  // namespace

int main() {
  TestWhatConfigTxtNames();
  TestThePrefixLineIsTurnedInPlace();
  TestALineAcrossTwoSectorsIsNotTurned();
  TestWhatACardsConfigTxtHolds();
  TestTheSwitchAnInstallMade();
  TestTheFirmwaresRule();
  TestTheNewKernelBeingWrittenStartsTheOld();
  TestAVerifiedKernelNotYetSwitchedStartsTheOld();
  TestTheSwitchedKernelStartsWithTheOldStillThere();
  TestTheOldKernelIsRemovedLast();
  TestTheNext4CardDoesNotStart();
  TestASwitchBackToTheRootNamesNoPrefix();
  TestEveryStepTheOtherWayRound();
  TestACardWithoutTheLayoutTakesNoKernel();
  return prvsly::test::Finish();
}
