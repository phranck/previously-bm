/**
 * @file kernel_install_test.cpp
 * @brief Runs whole kernel installs over a card made as `make card` makes it, and resolves what the Pi 4 firmware starts afterwards, as `config.txt`'s `[pi4]` `kernel=`, its `os_prefix` and the card's files say.
 *
 * The card holds the release's `config.txt` (`sdcard/config.txt`, its prefix
 * line off), the device trees in the root and in `kernel/`, and the running
 * kernel in the root. Every install here runs the code the Pi runs
 * (`PutKernelInPlace()` over `PrefixSwitch`); only the file operations are in
 * memory. The firmware is `FirmwareStarts()`, written from the Raspberry Pi
 * documentation (`config_txt/conditional.adoc`, `config_txt/boot.adoc`) and
 * from what next4 showed: it does not fall back from a prefix whose folder
 * holds no kernel.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "interface/admin-crypto/sha256.hpp"
#include "interface/admin-frame/frame_rig.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-frame/start_check.hpp"
#include "interface/admin-kernel/kernel_place.hpp"
#include "interface/admin-kernel/prefix_switch.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>

namespace {

using prvsly::admin::ConfigEdit;
using prvsly::admin::ConfigFiles;
using prvsly::admin::KernelFiles;
using prvsly::admin::KernelPaths;
using prvsly::admin::KernelSlot;
using prvsly::admin::KernelStartable;
using prvsly::admin::kConfigPath;
using prvsly::admin::kPrefixLineOff;
using prvsly::admin::kPrefixLineOn;
using prvsly::admin::PrefixState;
using prvsly::admin::PrefixSwitch;
using prvsly::admin::PutKernelInPlace;
using prvsly::admin::TargetSlot;
using prvsly::crypto::Sha256Digest;
using prvsly::test::Check;

constexpr const char *kName = "kernel install";
/// The release's `config.txt`, from the tree's root, where the host tests run.
constexpr const char *kReleaseConfigPath = "sdcard/config.txt";
/// The Pi 4's kernel names, as `CardKernelStore` makes them.
constexpr KernelPaths kPaths{.root = "/previously-pi4.img",
                             .root_incoming = "/previously-pi4.img.new",
                             .preferred = "/kernel/previously-pi4.img",
                             .preferred_incoming = "/kernel/previously-pi4.img.new"};
/// The device trees a card holds, in the root and in `kernel/` (`make card`).
constexpr std::array<std::string_view, 5> kDeviceTrees{"bcm2711-rpi-4-b.dtb", "bcm2711-rpi-400.dtb", "bcm2712-rpi-5-b.dtb", "bcm2712-rpi-500.dtb",
                                                       "bcm2712d0-rpi-5-b.dtb"};
constexpr std::string_view kKernelFolder = "/kernel/";      ///< The prefix folder on the card.
constexpr std::string_view kRunning = "the running kernel";  ///< The kernel in the root when the first install comes.
constexpr std::string_view kNew = "the new kernel";          ///< The kernel the first install puts on the card.
constexpr std::string_view kNext = "the next kernel";        ///< The kernel of the install after that one.
constexpr int kPowerStays = 1000;  ///< A step count larger than any install takes, so the power stays on.
constexpr int kStepsTried = 8;     ///< The power cuts tried, after `0` to `kStepsTried` steps; more than any install takes.

/**
 * @brief A file's whole text.
 * @param path Its path from the tree's root.
 * @return Its bytes; empty if it cannot be read.
 */
std::string FileText(const char *path) {
  std::ifstream file(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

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

/** @brief A card in memory, its files by path, that can lose its power; `config.txt`'s switch is the Pi's own, `PrefixSwitch`. */
class MemoryCard final : public KernelFiles, public ConfigFiles {
public:
  std::map<std::string, std::string, std::less<>> files;  ///< The files by path; none at the start.
  int steps_left = kPowerStays;                            ///< The writes that still reach the card; after them it has lost its power.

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

  /** @brief Removes a file while the power lasts. @param path The path. @return `true` once it is gone, also if it was not there. */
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

  /** @brief What `config.txt` names, by the Pi's own reading. @return `PrefixSwitch::State()`. */
  PrefixState Prefix() override { return m_Switch.State(); }

  /** @brief Whether `kernel/` holds each device tree of the root. @return `true` if it does. */
  bool DeviceTreesReady() override {
    return std::ranges::all_of(kDeviceTrees, [this](std::string_view name) { return !Exists("/" + std::string(name)) || Exists(InFolder(name)); });
  }

  /** @brief Whether `config.txt` has the layout, by the Pi's own reading. @return `PrefixSwitch::Ready()`. */
  bool ConfigReady() override { return m_Switch.Ready(); }

  /** @brief Names the prefix by the Pi's own switch. @return `PrefixSwitch::Name()`. */
  bool NamePrefix() override { return m_Switch.Name(); }

  /** @brief Turns the prefix off by the Pi's own switch. @return `PrefixSwitch::Unname()`. */
  bool UnnamePrefix() override { return m_Switch.Unname(); }

  /**
   * @brief Reads a file whole into room.
   * @param path The path. @param room Where it goes.
   * @return A view of it in @p room; `std::nullopt` if it is not there or larger than @p room.
   */
  std::optional<std::string_view> ReadWhole(std::string_view path, std::span<char> room) override {
    const auto found = files.find(path);
    if (found == files.end() || found->second.size() > room.size()) {
      return std::nullopt;
    }
    std::ranges::copy(found->second, room.begin());
    return std::string_view{room.data(), found->second.size()};
  }

  /**
   * @brief Writes bytes over a file where it stands, as one write, while the power lasts.
   * @param path The path. @param edit Where and what.
   * @return `false` without power, for a missing file, or for bytes past its end.
   */
  bool WriteAt(std::string_view path, const ConfigEdit &edit) override {
    const auto found = files.find(path);
    if (!Step() || found == files.end() || edit.offset + edit.bytes.size() > found->second.size()) {
      return false;
    }
    found->second.replace(edit.offset, edit.bytes.size(), edit.bytes);
    return true;
  }

  /** @brief What a path holds. @param path The path. @return Its content; empty if there is no such file. */
  [[nodiscard]] std::string At(std::string_view path) const {
    const auto found = files.find(path);
    return found == files.end() ? std::string{} : found->second;
  }

private:
  /** @brief Counts one write to the card. @return `false` once the power is gone. */
  bool Step() { return steps_left-- > 0; }

  /** @brief A device tree's path in `kernel/`. @param name Its name. @return The path. */
  static std::string InFolder(std::string_view name) { return std::string(kKernelFolder) + std::string(name); }

  PrefixSwitch m_Switch{*this};  ///< `config.txt`'s switch over this card, the Pi's.
};

/**
 * @brief What the Pi 4 firmware starts from a card.
 *
 * It reads `config.txt` top to bottom. A line in brackets is a filter:
 * `[all]` and `[pi4]` apply on a Pi 4 B, every other one (`[pi0]`, `[pi5]`,
 * ...) keeps the lines after it from applying, up to the next filter.
 * `kernel=` names the kernel, `os_prefix=` what is put in front of its path,
 * and the last line that applies wins. A comment (`#`) is no setting. The
 * kernel is loaded from `/` and the prefix and the name, and with none there
 * nothing starts, also when the prefix's folder is empty (next4, check 2 at
 * `a66ac5c`). Without `config.txt` the default `kernel8.img` is looked for,
 * which these cards do not have.
 *
 * @param card The card.
 * @return The content of the kernel it starts; empty if it starts none.
 */
std::string FirmwareStarts(const MemoryCard &card) {
  if (!card.files.contains(kConfigPath)) {
    return card.At("/kernel8.img");
  }
  std::istringstream lines(card.At(kConfigPath));
  bool applies = true;
  std::string kernel = "kernel8.img";
  std::string prefix;
  for (std::string line; std::getline(lines, line);) {
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    if (line.empty() || line.front() == '#') {
      continue;
    }
    if (line.front() == '[') {
      applies = line == "[all]" || line == "[pi4]";
      continue;
    }
    const std::size_t equals = line.find('=');
    if (!applies || equals == std::string::npos) {
      continue;
    }
    const std::string key = line.substr(0, equals);
    if (key == "kernel") {
      kernel = line.substr(equals + 1);
    } else if (key == "os_prefix") {
      prefix = line.substr(equals + 1);
    }
  }
  return card.At("/" + prefix + kernel);
}

/**
 * @brief A card as `make card` makes it, running a kernel from the root, with the next kernel uploaded into `kernel/`.
 * @param card The card, empty.
 */
void PutCard(MemoryCard &card) {
  card.files.emplace(std::string(kConfigPath), FileText(kReleaseConfigPath));
  card.files.emplace("/cmdline.txt", "cmdline");
  card.files.emplace("/armstub8-rpi4.bin", "armstub");
  for (const std::string_view name : kDeviceTrees) {
    card.files.emplace("/" + std::string(name), "tree " + std::string(name));
    card.files.emplace(std::string(kKernelFolder) + std::string(name), "tree " + std::string(name));
  }
  card.files.emplace(std::string(kPaths.root), std::string(kRunning));
  card.files.emplace(std::string(kPaths.preferred_incoming), std::string(kNew));
}

/**
 * @brief The card after the first install, running the new kernel from `kernel/`, with the next kernel uploaded into the root.
 * @param card The card, empty.
 */
void PutInstalledCard(MemoryCard &card) {
  PutCard(card);
  static_cast<void>(PutKernelInPlace(card, kPaths, KernelSlot::kPreferred, DigestOf(kNew)));
  card.files.emplace(std::string(kPaths.root_incoming), std::string(kNext));
}

void TestTheCardStartsTheRootsKernel() {
  MemoryCard card;
  PutCard(card);
  Check(FirmwareStarts(card) == kRunning && card.Prefix() == PrefixState::kNone && card.ConfigReady(), kName,
        "a card with the release's config.txt starts the root's kernel, and has the layout an install needs");
  Check(TargetSlot(card, kPaths) == KernelSlot::kPreferred, kName, "so a new kernel goes to kernel/");
}

void TestTheInstallIntoTheFolder() {
  MemoryCard card;
  PutCard(card);
  Check(static_cast<bool>(PutKernelInPlace(card, kPaths, KernelSlot::kPreferred, DigestOf(kNew))), kName, "the install into kernel/ says it is done");
  const std::string started = FirmwareStarts(card);
  Check(!started.empty() && DigestOf(started) == DigestOf(kNew), kName, "and the firmware resolves to a kernel with the new kernel's SHA-256");
  Check(card.Prefix() == PrefixState::kKernelFolder && card.At(kConfigPath).size() == FileText(kReleaseConfigPath).size(), kName,
        "config.txt names kernel/, its line turned on in place");
  Check(!card.Exists(kPaths.root) && KernelStartable(card, kPaths, DigestOf(kNew)), kName, "the root's kernel is gone, and a restart after it goes ahead");
}

void TestTheInstallBackIntoTheRoot() {
  MemoryCard card;
  PutInstalledCard(card);
  Check(TargetSlot(card, kPaths) == KernelSlot::kRoot, kName, "with the kernel started from kernel/, the next one goes to the root");
  Check(static_cast<bool>(PutKernelInPlace(card, kPaths, KernelSlot::kRoot, DigestOf(kNext))) && DigestOf(FirmwareStarts(card)) == DigestOf(kNext), kName,
        "after that install the firmware resolves to it in the root");
  Check(card.At(kConfigPath) == FileText(kReleaseConfigPath) && !card.Exists(kPaths.preferred), kName,
        "config.txt is the release's again, byte for byte, and the kernel in kernel/ is gone");
}

void TestAPowerCutAtEveryStep() {
  for (int steps = 0; steps <= kStepsTried; ++steps) {
    MemoryCard card;
    PutCard(card);
    card.steps_left = steps;
    const bool placed = static_cast<bool>(PutKernelInPlace(card, kPaths, KernelSlot::kPreferred, DigestOf(kNew)));
    const std::string started = FirmwareStarts(card);
    Check(started == kRunning || started == kNew, kName, "a power cut at any step of the install into kernel/ leaves a kernel the firmware starts");
    Check(placed == (started == kNew), kName, "and the install says it is done exactly when the new kernel starts");
  }
  for (int steps = 0; steps <= kStepsTried; ++steps) {
    MemoryCard card;
    PutInstalledCard(card);
    card.steps_left = steps;
    const bool placed = static_cast<bool>(PutKernelInPlace(card, kPaths, KernelSlot::kRoot, DigestOf(kNext)));
    const std::string started = FirmwareStarts(card);
    Check(started == kNew || started == kNext, kName, "a power cut at any step of the install into the root leaves a kernel the firmware starts");
    Check(placed == (started == kNext), kName, "and that install says it is done exactly when its kernel starts");
  }
}

void TestACardWithoutTheLayoutTakesNoKernel() {
  MemoryCard card;
  PutCard(card);
  std::string config = card.At(kConfigPath);
  config.erase(config.find(kPrefixLineOff), kPrefixLineOff.size() + 1);
  card.files[std::string(kConfigPath)] = config;
  const auto before = card.files;
  Check(!card.ConfigReady() && !PutKernelInPlace(card, kPaths, KernelSlot::kPreferred, DigestOf(kNew)), kName,
        "a card whose config.txt has no prefix line takes no kernel");
  auto expected = before;
  expected.erase(std::string(kPaths.preferred_incoming));
  Check(card.files == expected && FirmwareStarts(card) == kRunning, kName, "the kernel sent is removed, and nothing else on the card changes, config.txt least of all");

  MemoryCard bare;
  PutCard(bare);
  bare.files.erase(std::string(kKernelFolder) + std::string(kDeviceTrees.at(0)));
  Check(!PutKernelInPlace(bare, kPaths, KernelSlot::kPreferred, DigestOf(kNew)) && FirmwareStarts(bare) == kRunning && bare.Prefix() == PrefixState::kNone, kName,
        "a card whose kernel/ lacks a device tree takes no kernel there, and none is copied");
}

void TestTheFolderEmptyWithThePrefixNamedIsNotRestarted() {
  // A card left as a66ac5c's install left next4: the prefix named, kernel/ with the device trees only, a kernel in the root.
  MemoryCard card;
  PutCard(card);
  std::string config = card.At(kConfigPath);
  config.replace(config.find(kPrefixLineOff), kPrefixLineOff.size(), kPrefixLineOn);
  card.files[std::string(kConfigPath)] = config;
  card.files.erase(std::string(kPaths.preferred_incoming));
  Check(FirmwareStarts(card).empty() && !KernelStartable(card, kPaths, std::nullopt), kName, "on such a card the firmware starts nothing, and the start check says so");

  /** @brief The board's start check over the card, as `CardKernelStore::KernelStartable()` asks it. */
  class CardStartCheck final : public prvsly::admin::StartCheck {
  public:
    /** @brief A check. @param checked The card. */
    explicit CardStartCheck(MemoryCard &checked) : m_Card(checked) {}
    /** @brief Whether the kernel the firmware would start is there. @return `KernelStartable()` over the card. */
    bool KernelStartable() override { return prvsly::admin::KernelStartable(m_Card, kPaths, std::nullopt); }

  private:
    MemoryCard &m_Card;  ///< The card, from the constructor.
  };
  CardStartCheck check(card);
  prvsly::admin::Rig rig;
  rig.frame.emplace(rig.platform, &rig.password, rig.sessions, rig.attempts, rig.route_sets, nullptr, &check);
  const std::string cookie = prvsly::admin::CookieOf(rig.OpenSession());
  const prvsly::admin::RigSent reboot = prvsly::admin::SendThrough(rig, prvsly::admin::RigPost("/api/reboot", {}, cookie));
  Check(reboot.reply.status == 409 && !reboot.power.has_value() && reboot.reply.body.find(prvsly::admin::kReasonKernelNotStartable) != std::string::npos, kName,
        "so POST /api/reboot is refused with 409 kernel.not-startable, and the Pi keeps running");
}

}  // namespace

int main() {
  TestTheCardStartsTheRootsKernel();
  TestTheInstallIntoTheFolder();
  TestTheInstallBackIntoTheRoot();
  TestAPowerCutAtEveryStep();
  TestACardWithoutTheLayoutTakesNoKernel();
  TestTheFolderEmptyWithThePrefixNamedIsNotRestarted();
  return prvsly::test::Finish();
}
