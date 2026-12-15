/**
 * @file release_update_test.cpp
 * @brief Tests the lookup and the install of a release (`release_update.hpp`) against a GitHub kept in memory: the kernel goes in place and the machine restarts only where it arrived whole, has the digest the signed list names, and the list's signature verifies; anything else leaves the kernel that runs; and the watch that looks on the machine's own.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "core/testing/file_text.hpp"
#include "core/testing/hex_string.hpp"
#include "interface/admin-crypto/sha256.hpp"
#include "interface/admin-disks/disk_reasons.hpp"
#include "interface/admin-disks/memory_disk_store.hpp"
#include "interface/admin-fetch/memory_transport.hpp"
#include "interface/admin-frame/fixed_platform.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-kernel/kernel_blocks.hpp"
#include "interface/admin-kernel/memory_kernel_store.hpp"
#include "interface/admin-update/boot_trial.hpp"
#include "interface/admin-update/release_update.hpp"

#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <unistd.h>
#include <utility>
#include <vector>

namespace {

using prvsly::admin::FixedPlatform;
using prvsly::admin::Job;
using prvsly::admin::JobRecord;
using prvsly::admin::JobRunner;
using prvsly::admin::KernelBlocks;
using prvsly::admin::MemoryKernelStore;
using prvsly::admin::PowerAction;
using prvsly::admin::ReleaseSignature;
using prvsly::admin::ReleaseUpdate;
using prvsly::admin::ReleaseUpdating;
using prvsly::admin::StartCheck;
using prvsly::fetch::MemoryTransport;
using prvsly::fetch::OkResponse;
using prvsly::fetch::StatusResponse;
using prvsly::test::Check;

/// The name the checks report under.
constexpr const char *kName = "release update";

/// The board the tests install for.
constexpr std::string_view kKernelName = "previously-pi5.img";

/// The release newer than the platform's `1.2.3-test`.
constexpr std::string_view kNewTag = "v1.3.0";

/// Where its files are, before each one's name.
constexpr std::string_view kFolder = "https://github.com/phranck/previously-bm/releases/download/v1.3.0/";

/// Where GitHub redirects the kernel's download to, as it does for every file of a release.
constexpr std::string_view kKernelStorage = "https://release-assets.githubusercontent.com/kernel?sig=1";

/**
 * @brief The new kernel's bytes: two blocks and a part, so the store is handed several, none of them alike.
 * @return The same bytes on every call.
 */
const std::string &NewKernel() {
  static const std::string kernel = [] {
    std::string bytes(prvsly::admin::kKernelBlockBytes * 2 + 123, '\0');
    for (std::size_t index = 0; index < bytes.size(); ++index) {
      bytes[index] = static_cast<char>(index * 7 + 3);
    }
    return bytes;
  }();
  return kernel;
}

/**
 * @brief The digest of a text as `SHA256SUMS` lists it.
 * @param bytes The text.
 * @return 64 lowercase hex digits.
 */
std::string HexDigest(std::string_view bytes) {
  prvsly::crypto::Sha256 hash;
  hash.Update(std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t *>(bytes.data()), bytes.size()));  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the text's bytes
  return prvsly::test::HexString(hash.Finish());
}

/**
 * @brief One file of a release, as GitHub lists it.
 * @param name Its name.
 * @param size Its bytes.
 * @return The file as JSON.
 */
std::string Asset(std::string_view name, std::size_t size) {
  return R"({"name":")" + std::string{name} + R"(","size":)" + std::to_string(size) + R"(,"browser_download_url":")" + std::string{kFolder} + std::string{name} + R"("})";
}

/** @brief A signature check whose answer a test sets, and which remembers what it was given. */
class FakeSignature final : public ReleaseSignature {
public:
  /**
   * @brief Keeps what it was given.
   * @param sums The list of digests.
   * @param signature The signature.
   * @return `verifies`.
   */
  bool Verifies(std::span<const std::uint8_t> sums, std::span<const std::uint8_t> signature) override {
    checked_sums.assign(sums.begin(), sums.end());
    checked_signature.assign(signature.begin(), signature.end());
    return verifies;
  }

  bool verifies = true;                           ///< What `Verifies()` answers; `true` by default.
  std::string checked_sums{};                     ///< The list it was last given; empty at the start.
  std::string checked_signature{};                ///< The signature it was last given; empty at the start.
};

/** @brief A start check whose answer a test sets. */
class FakeStartCheck final : public StartCheck {
public:
  /**
   * @brief Answers as the test set it.
   * @return `startable`.
   */
  bool KernelStartable() override { return startable; }

  bool startable = true;  ///< What `KernelStartable()` answers; `true` by default.
};

/** @brief A runner that takes no job, as one that runs another does. */
class BusyRunner final : public JobRunner {
public:
  /**
   * @brief Takes nothing.
   * @return `false`, always.
   */
  bool Begin(Job & /*job*/) override { return false; }
};

class TrialCard final : public prvsly::admin::BootTrial {
public:
  explicit TrialCard(prvsly::admin::MemoryDiskStore &card, std::string_view kernel = kKernelName) : BootTrial(card, kernel), disk(card) { disk.free_bytes = 100000000; }
  std::string active_hash;
  std::string FirmwareHash() override { return active_hash; }
  bool Supported() override { return supported; }
  std::optional<bool> Missing(std::string_view path) override {
    ++probes;
    if (path == fail_stat) {
      return std::nullopt;
    }
    return !disk.files.contains(path);
  }
  bool Select(std::string_view text) override {
    auto &config = disk.files.at("/config.txt");
    if (fail_select || fail_restore) {
      config.replace(0, text.size() / 2, text.substr(0, text.size() / 2));
      if (fail_restore && !fail_select) {
        config.front() ^= 1;
      }
      fail_select = false;
      return false;
    }
    config = text;
    return true;
  }
  bool fail_select = false;
  bool fail_restore = false;
  std::string fail_stat;
  unsigned probes = 0;
  bool Create(std::string_view path, bool directory) override {
    if (path == fail_create || !disk.files.emplace(path, "").second) {
      return false;
    }
    if (!directory) {
      current = path;
    }
    return true;
  }
  bool Write(std::span<const char> bytes) override {
    disk.files.at(current).append(bytes.data(), bytes.size());
    return current != fail_write;
  }
  bool Close() override { current.clear(); return true; }
  bool Move(std::string_view from, std::string_view to) override {
    if (from == fail_move || Missing(to) != true || Missing(from) != false) {
      return false;
    }
    disk.files.emplace(to, disk.files.at(std::string{from}));
    return disk.files.erase(std::string{from}) == 1;
  }
  bool Remove(std::string_view path) override { return disk.files.erase(std::string{path}) == 1; }
  bool RequestTrial() override { armed = allow_arm; return armed; }
  prvsly::admin::MemoryDiskStore &disk;
  std::string current, fail_move, fail_create, fail_write;
  bool armed = false;
  bool supported = true;
  bool allow_arm = true;
};

/** @brief Everything an update stands on, with a GitHub that holds release 1.3.0, whole and signed. */
struct Rig {
  FixedPlatform platform{};                    ///< The machine, at `1.2.3-test`, a test build.
  MemoryTransport transport{};                 ///< GitHub.
  MemoryKernelStore store{};                   ///< The card's kernel.
  KernelBlocks blocks{store};                  ///< The kernel on its way, which an upload would share.
  FakeSignature signature{};                   ///< The release key's check; verifies by default.
  FakeStartCheck start_check{};                ///< The check before the restart; passes by default.
  std::string sums = HexDigest(NewKernel()) + "  " + std::string{kKernelName} + "\n";  ///< The release's `SHA256SUMS`, naming the new kernel's digest.
  prvsly::admin::MemoryDiskStore card{};  ///< Read-only installed files.
  TrialCard trial{card};
  ReleaseUpdate update;                   ///< The update under test.

  /** @brief GitHub with release 1.3.0, whose kernel is redirected to GitHub's storage, and the older 1.2.0. */
  explicit Rig(prvsly::admin::BootStage *stage = nullptr, bool production = false)
      : update(platform, ReleaseUpdating{.transport = &transport, .signature = &signature, .card = &card, .isolated = production ? &trial : stage, .kernel = &blocks,
                                         .start_check = &start_check, .kernel_name = kKernelName}) {
    std::string config = prvsly::test::FileText("card/config.txt");
    config.replace(config.find("arm_boost=1"), 11, "arm_boost=0");
    card.Put("/config.txt", config);
    card.Put("/cmdline.txt", "hostname=local-test\n");
    SetList(R"([{"tag_name":")" + std::string{kNewTag} + R"(","body":"New.","assets":[)" + Asset(kKernelName, NewKernel().size()) + "," + Asset("SHA256SUMS", sums.size()) + "," +
            Asset("SHA256SUMS.sig", 3) + R"(]},{"tag_name":"v1.2.0","assets":[]}])");
    transport.answers[std::string{kFolder} + "SHA256SUMS"] = OkResponse(sums);
    transport.answers[std::string{kFolder} + "SHA256SUMS.sig"] = OkResponse("sig");
    transport.answers[std::string{kFolder} + std::string{kKernelName}] = "HTTP/1.1 302 Found\r\nLocation: " + std::string{kKernelStorage} + "\r\nContent-Length: 0\r\n\r\n";
    transport.answers[std::string{kKernelStorage}] = OkResponse(NewKernel());
  }

  /**
   * @brief Sets GitHub's list of releases.
   * @param list The list as JSON.
   */
  void SetList(const std::string &list) { transport.answers[std::string{prvsly::admin::kReleaseListAddress}] = OkResponse(list); }

  /**
   * @brief Asks for an install and runs it, without a runner, in the next tick.
   * @return The record afterwards.
   */
  const JobRecord &Install() {
    const bool asked = update.AskToInstall(1000.0);
    Check(asked, kName, "an install is taken where none runs");
    update.Tick(1001.0);
    return *update.Record();
  }

  /**
   * @brief Whether the kernel that runs stayed: nothing put in place, and no restart.
   * @return `true` where it did.
   */
  [[nodiscard]] bool KernelStayed() const { return store.placed.empty() && platform.Powered().empty() && !blocks.Busy(); }
};

/** @brief Checks an install that goes through: the kernel in place, then the restart in the next tick. */
void TestAnInstallThatGoesThrough() {
  Rig rig;
  const JobRecord &record = rig.Install();
  Check(rig.store.placed == NewKernel() && rig.store.commits == 1, kName, "the new kernel is in place, byte for byte, after the redirect to GitHub's storage");
  Check(rig.signature.checked_sums == rig.sums && rig.signature.checked_signature == "sig", kName, "the signature is checked over the list as it was downloaded");
  Check(record.running && record.changed && record.step == prvsly::admin::kStepNewestTool && record.step_number == 2 && record.step_count == 2 &&
            record.doing == prvsly::admin::kDoingInstalling && record.part_done == NewKernel().size(),
        kName, "the record runs on at the second step, installing, with every byte counted");
  Check(rig.platform.Powered().empty(), kName, "the tick that put the kernel in place does not restart yet");
  rig.update.Tick(1002.0);
  Check(rig.platform.Powered() == std::vector<PowerAction>{PowerAction::kRestart}, kName, "the next tick restarts the machine into it");
  rig.update.Tick(1003.0);
  Check(rig.platform.Powered().size() == 1, kName, "and only once");
  Check(!rig.update.AskToInstall(1004.0), kName, "no second install is taken while the machine goes down");
}

/** @brief Checks that a new kernel is not started where the place config.txt names holds none. */
void TestNoRestartWithoutAStartableKernel() {
  Rig rig;
  rig.start_check.startable = false;
  static_cast<void>(rig.Install());
  rig.update.Tick(1002.0);
  const JobRecord &record = *rig.update.Record();
  Check(rig.platform.Powered().empty() && !record.running && !record.ok && record.failure.reason == prvsly::admin::kReasonKernelNotStartable, kName,
        "where the start check fails, the machine is not restarted and the install ends kernel.not-startable");
}

/// The archive made with the actual Python writer, larger than one TLS record.
const std::string &BootFixture() {
  static const std::string bytes = prvsly::test::FileText(PRVSLY_BOOT_FIXTURE);
  return bytes;
}

/// An independent on-disk generation under an exclusively created directory.
class Scratch final : public prvsly::admin::BootStage {
public:
  bool Publish(const prvsly::admin::BootSettings &) override {
    Check(false, kName, "a scratch target must never publish");
    return false;
  }
  bool Arm() override {
    Check(false, kName, "a scratch target must never set reboot flags");
    return false;
  }

  ~Scratch() override {
    refuse_cleanup = false;
    static_cast<void>(Discard());
  }

  std::optional<std::uint64_t> FreeBytes() override { return free_bytes; }

  bool Begin() override {
    ++begins;
    if (!folder.empty()) {
      return false;
    }
    char path[] = "build/boot-stage-XXXXXX";
    if (mkdtemp(path) == nullptr) {
      return false;
    }
    folder = path;
    if (on_begin) {
      on_begin();
    }
    std::filesystem::create_directory(folder / "overlays");
    std::filesystem::create_directory(folder / "kernel");
    return true;
  }

  bool Open(std::string_view name) override {
    current = folder / name;
    file = std::fopen(current.c_str(), "wbx");
    return file != nullptr;
  }

  bool Write(std::span<const char> bytes) override {
    largest = std::max(largest, bytes.size());
    const auto count = writes++ == stop ? bytes.size() / 2 : bytes.size();
    return std::fwrite(bytes.data(), 1, count, file) == bytes.size();
  }

  std::optional<prvsly::crypto::Sha256Digest> ReadBack() override {
    if (std::fclose(std::exchange(file, nullptr)) != 0) {
      return std::nullopt;
    }
    return Digest();
  }

  std::optional<prvsly::crypto::Sha256Digest> MirrorTree(std::string_view name) override {
    current = folder / "kernel" / name;
    std::error_code error;
    if (!std::filesystem::copy_file(folder / name, current, error)) {
      return std::nullopt;
    }
    return Digest();
  }

  std::optional<prvsly::crypto::Sha256Digest> Digest() {
    if (current.lexically_relative(folder) == damage) {
      std::ofstream(current, std::ios::app) << "damage";
    }
    std::ifstream input(current, std::ios::binary);
    std::array<char, 4096> bytes{};
    prvsly::crypto::Sha256 hash;
    while (input) {
      input.read(bytes.data(), bytes.size());
      hash.Update({reinterpret_cast<const std::uint8_t *>(bytes.data()), static_cast<std::size_t>(input.gcount())});
    }
    if (!input.eof() || input.bad()) {
      return std::nullopt;
    }
    return hash.Finish();
  }

  bool Discard() override {
    if (file != nullptr) {
      std::fclose(std::exchange(file, nullptr));
    }
    if (refuse_cleanup) {
      return false;
    }
    if (!folder.empty()) {
      std::filesystem::remove_all(folder);
      folder.clear();
    }
    return true;
  }

  std::function<void()> on_begin{};
  bool refuse_cleanup = false;
  std::filesystem::path folder{};
  std::filesystem::path current{};
  std::FILE *file = nullptr;
  std::optional<std::uint64_t> free_bytes = 1024 * 1024;
  std::optional<unsigned> stop{};
  std::string damage{};
  unsigned writes = 0;
  unsigned begins = 0;
  std::size_t largest = 0;
};

/** @brief Serve a boot release through the ordinary update job. */
void ServeBoot(Rig &rig, const std::string &bytes, bool listed = true, bool signed_boot = true, bool duplicate = false) {
  rig.sums = HexDigest("pi4") + "  previously-pi4.img\n" + HexDigest(NewKernel()) + "  " + std::string{kKernelName} + "\n";
  if (signed_boot) {
    rig.sums += HexDigest(bytes) + "  previously-boot.tar\n";
  }
  rig.transport.answers[std::string{kFolder} + "SHA256SUMS"] = OkResponse(rig.sums);
  rig.transport.answers[std::string{kFolder} + "previously-boot.tar"] = OkResponse(bytes);
  const auto boot = Asset("previously-boot.tar", bytes.size()) + ",";
  rig.SetList(R"([{"tag_name":"v1.3.0","assets":[)" + Asset("previously-pi4.img", 3) + "," + Asset(kKernelName, NewKernel().size()) + "," +
              (listed ? boot : "") + (duplicate ? boot : "") + Asset("SHA256SUMS", rig.sums.size()) + "," + Asset("SHA256SUMS.sig", 3) + "]}]");
}

/** @brief Stage from a genuinely streamed archive, including an independently verified kernel. */
void TestPi4Firmware() {
  using namespace prvsly::admin;
  constexpr std::string_view pi4 = "previously-pi4.img";
  for (const bool matched : {false, true}) {
    Rig rig;
    TrialCard trial(rig.card, pi4);
    ServeBoot(rig, BootFixture());
    rig.transport.answers[std::string{kFolder} + std::string{pi4}] = OkResponse("pi4");
    ReleaseUpdate update(rig.platform, ReleaseUpdating{.transport = &rig.transport, .signature = &rig.signature, .card = &rig.card,
                                                       .isolated = &trial, .kernel = &rig.blocks, .start_check = &rig.start_check, .kernel_name = pi4});
    Check(update.AskToInstall(1), kName, "Pi 4 accepts the release");
    update.Tick(2);
    update.Tick(3);
    TrialCard running(rig.card, pi4);
    running.active_hash = matched ? "abababababababababababababababababababab" : std::string(40, 'b');
    Check(trial.armed && running.Confirm(rig.card.files.at("/pv000001/trial.txt").substr(8, 64), "1.3.0", true) ==
          (matched ? TrialResult::Promoted : TrialResult::Reverted), kName, "Pi 4 checks the running VideoCore hash before promotion");
  }
}

/** @brief Exercise both shipped single-partition selectors regardless of which one the checkout supplies. */
void TestStockProfiles() {
  using namespace prvsly::admin;
  const auto source = prvsly::test::FileText("card/config.txt");
  constexpr std::string_view cm4 = "[cm4]\notg_mode=1\n";
  auto classic = source;
  if (const auto pos = classic.find(cm4); pos != std::string::npos) {
    classic.erase(pos, cm4.size());
  }
  auto current = classic;
  current.insert(current.find("[pi5]\n"), cm4);
  // Keep the USTAR member size and header. Trade one comment for space for either profile.
  const auto archive = [&](std::string config) {
    config.erase(0, config.find('\n') + 1);
    config.resize(source.size(), '\n');
    auto bytes = BootFixture();
    bytes.replace(bytes.find(source), source.size(), config);
    return bytes;
  };
  auto changed = current;
  changed.at(changed.find("boot_delay=0") + 11) = '1';
  const auto candidate = archive(changed);
  // A change outside the display merge must use the exact stock profile.
  auto memory = current;
  memory.replace(memory.find("gpu_mem=64"), 10, "gpu_mem=80");
  for (const auto &profile : {classic, current}) {
    Rig stock(nullptr, true);
    stock.card.files.at("/config.txt") = profile;
    ServeBoot(stock, archive(memory));
    Check(stock.Install().changed && stock.card.files.at("/pv000001/config.txt").find("gpu_mem=80") != std::string::npos, kName,
          "both official profiles accept a signed non-display change");
    for (const bool custom : {false, true}) {
      Rig rig(nullptr, true);
      auto &files = rig.card.files;
      auto &local = files.at("/config.txt");
      local = profile;
      local.replace(local.find("arm_boost=1"), 11, "arm_boost=0");
      local.replace(local.find("#os_prefix=kernel"), 17, "os_prefix=kernel/");
      if (custom) {
        local += "# keep this display setting\nhdmi_safe=1\n";
      }
      files["/start4.elf"] = "previous firmware";
      const auto before = files;
      ServeBoot(rig, candidate);
      const auto &job = rig.Install();
      rig.update.Tick(1002.0);
      Check(job.changed && rig.trial.armed && local == before.at("/config.txt"), kName, "both stock profiles stage the new CM4 release without switching");
      if (!rig.trial.armed) {
        continue;
      }
      TrialCard after(rig.card);
      Check(after.Confirm(files.at("/pv000001/trial.txt").substr(8, 64), "1.3.0", true) == TrialResult::Promoted &&
                local.find(cm4) != std::string::npos && local.find("boot_delay=1") != std::string::npos && local.find("arm_boost=0") != std::string::npos &&
                (!custom || local.find("hdmi_safe=1") != std::string::npos) && files.at("/cmdline.txt") == before.at("/cmdline.txt") &&
                files.at("/pv000001/previous.txt") == before.at("/config.txt") && files.at("/start4.elf") == before.at("/start4.elf") &&
                files.at("/pv000001/start4.elf") != before.at("/start4.elf"), kName, "promotion keeps local settings, original selector and previous firmware");
      if (custom) {
        Check(files.at("/pv000001/config.txt").find("# keep this display setting\nhdmi_safe=1\n") != std::string::npos, kName,
              "the staged configuration keeps the display comment");
        Rig follow(nullptr, true);
        follow.card.files = files;
        ServeBoot(follow, archive(current));
        Check(follow.Install().changed && follow.card.files.at("/pv000002/config.txt").find("# keep this display setting\nhdmi_safe=1\n") != std::string::npos &&
                  follow.card.files.at("/pv000002/config.txt").find("boot_delay=0") != std::string::npos, kName,
              "a follow-up release can restore the managed boot delay without losing display edits");
      }
    }
  }

  Rig first(nullptr, true);
  auto &config = first.card.files.at("/config.txt");
  config = current;
  config.insert(config.find("otg_mode=1"), "# custom CM4 display\nhdmi_safe=1\n");
  ServeBoot(first, archive(current));
  static_cast<void>(first.Install());
  first.update.Tick(1002.0);
  TrialCard running(first.card);
  const auto &active = first.card.files;
  const bool promoted = first.trial.armed && running.Confirm(active.at("/pv000001/trial.txt").substr(8, 64), "1.3.0", true) == TrialResult::Promoted;
  Check(promoted && active.at("/pv000001/config.txt").find("# custom CM4 display\nhdmi_safe=1\n") != std::string::npos, kName,
        "display-only edits retain comments inside the CM4 section");
  if (promoted) {
    Rig downgrade(nullptr, true);
    downgrade.card.files = active;
    ServeBoot(downgrade, archive(classic));
    Check(downgrade.Install().failure.reason == kReasonBootSwitchUnavailable && downgrade.trial.probes == 0 && downgrade.card.files == active, kName,
          "a managed CM4 section with display edits cannot lose its USB host setting");
    Rig next(nullptr, true);
    next.card.files = active;
    auto firmware = candidate;
    firmware.at(firmware.find("boot_delay=1") + 11) = '3';
    firmware.at(firmware.find("start4.elfstart4.elf")) ^= 1;
    ServeBoot(next, firmware);
    static_cast<void>(next.Install());
    next.update.Tick(1002.0);
    TrialCard reboot(next.card);
    const auto &updated = next.card.files;
    Check(next.trial.armed && reboot.Confirm(updated.at("/pv000002/trial.txt").substr(8, 64), "1.3.0", true) == TrialResult::Promoted &&
              updated.at("/config.txt").find("boot_delay=3") != std::string::npos && updated.at("/pv000002/previous.txt") == config && updated.at("/pv000002/start4.elf") != active.at("/pv000001/start4.elf") &&
              updated.at("/pv000002/config.txt").find("# custom CM4 display\nhdmi_safe=1\n") != std::string::npos &&
              updated.at("/config.txt").find("[cm4]\nhdmi_safe=1\notg_mode=1\n[pi5]") != std::string::npos, kName,
          "a subsequent firmware trial keeps the managed CM4 display settings and previous selector");
  }
  const auto reject = [&](const std::string &local, const std::string &bytes) {
    Rig rig(nullptr, true);
    rig.card.files.at("/config.txt") = local;
    const auto before = rig.card.files;
    ServeBoot(rig, bytes);
    Check(rig.Install().failure.reason == kReasonBootSwitchUnavailable && rig.trial.probes == 0 && rig.KernelStayed() && rig.card.files == before, kName,
          "an ambiguous selector or a CM4 downgrade fails before staging");
  };
  reject(current, archive(classic));
  auto local_delay = current;
  local_delay.at(local_delay.find("boot_delay=0") + 11) = '7';
  reject(local_delay, candidate);
  reject(current + "include local.txt\n", candidate);
  reject(current + "otg_mode=0\n", candidate);
  reject(classic + std::string{cm4}, candidate);
  reject(current + std::string{cm4}, candidate);
}

void TestProductionTrial() {
  using namespace prvsly::admin;
  for (const auto *failure : {"", "reset", "token", "version", "tree", "kernel", "selector", "old", "new", "arm", "changed", "unsupported", "collision", "write", "mkdir", "fallback", "stat", "restore", "exhausted", "custom", "unrecognized"}) {
    const std::string fault{failure};
    Rig rig(nullptr, true);
    auto &files = rig.card.files;
    files["/previously-pi5.img"] = "previous kernel";
    files["/start4.elf"] = "previous firmware";
    files["/pv000001"] = "user";
    if (fault == "collision") {
      files["/tryboot.txt"] = "user";
    }
    if (fault == "exhausted") {
      for (int i = 1; i <= 64; ++i) {
        files["/pv" + std::to_string(1000000 + i).substr(1)] = "user";
      }
    }
    if (fault == "custom") {
      files.at("/config.txt") += "hdmi_safe=1\n";
    }
    if (fault == "unrecognized") {
      files.at("/config.txt") += "include local.txt\n";
    }
    if (fault == "stat") {
      rig.trial.fail_stat = "/pv000001";
    }
    const auto before = files;
    const std::string root = "/pv000002/";
    rig.trial.supported = fault != "unsupported";
    rig.trial.allow_arm = fault != "arm";
    rig.start_check.startable = fault != "fallback";
    if (fault == "write") {
      rig.trial.fail_write = root + "b/overlays/bcm2712d0.dtbo";
    }
    if (fault == "mkdir") {
      rig.trial.fail_create = root + "b";
    }
    ServeBoot(rig, BootFixture());
    const auto &job = rig.Install();
    if (fault == "changed") {
      files.at(root + "start4.elf").front() ^= 1;
    }
    rig.update.Tick(1002.0);
    if (fault == "arm" || fault == "changed" || fault == "unsupported" || fault == "collision" || fault == "write" || fault == "mkdir" || fault == "fallback" ||
        fault == "stat" || fault == "exhausted" || fault == "unrecognized") {
      Check(rig.trial.probes <= (fault == "stat" ? 5U : 68U), kName, "directory collisions are bounded and probe errors stop immediately");
      Check(!job.changed && !job.running && !rig.trial.armed && rig.KernelStayed() && files == before, kName, "failure before restart preserves the entire existing card");
      continue;
    }
    Check(job.running && job.changed && rig.trial.armed && rig.store.placed.empty() && rig.platform.Powered() == std::vector<PowerAction>{PowerAction::kRestart} &&
              files.at("/config.txt") == before.at("/config.txt") && files.at(root + "a/previously-pi5.img") == NewKernel(), kName, "trial restart leaves the old default");
    TrialCard after(rig.card);
    const auto token = files.at(root + "trial.txt").substr(8, 64);
    if (fault == "tree") {
      files.at(root + "b/bcm2712-rpi-500.dtb").front() ^= 1;
    } else if (fault == "kernel") {
      files.at(root + "a/previously-pi5.img").front() ^= 1;
    } else if (fault == "selector") {
      files.at("/tryboot.txt").front() ^= 1;
    } else if (fault == "old") {
      after.fail_move = "/tryboot.txt";
    } else if (fault == "new") {
      after.fail_select = true;
    } else if (fault == "restore") {
      after.fail_select = true;
      after.fail_restore = true;
    }
    const auto result = after.Confirm(fault == "token" ? "wrong" : token, fault == "version" ? "old" : "1.3.0", fault != "reset");
    Rig status;
    status.update.ReportTrial(result, 1);
    const auto *outcome = status.update.Record();
    if (result == TrialResult::Ordinary) {
      Check(outcome == nullptr, kName, "ordinary boot does not invent an install");
    } else {
      Check(outcome && !outcome->running && outcome->ok == (result == TrialResult::Promoted) &&
            outcome->changed == outcome->ok && outcome->undone == (result == TrialResult::Reverted), kName, "Cockpit receives the verified result");
    }
    if (fault == "restore") {
      Check(outcome && outcome->failure.reason == "setup.boot-repair", kName, "the Cockpit distinguishes an uncertain restore");
      Check(result == TrialResult::Repair && files.at(root + "previous.txt") == before.at("/config.txt") && files.contains("/config.txt"), kName,
            "a persistent restore failure keeps the backup and reports repair without unlinking the selector");
      continue;
    }
    if (fault == "token" || fault == "new") {
      TrialCard fallback(rig.card);
      Check(fallback.Confirm("", "1.2.3", false) == TrialResult::Reverted && !files.contains("/tryboot.txt"), kName,
            "fallback reports a rejected trial after orderly restart");
    }
    if (fault == "reset") {
      Rig retry(nullptr, true);
      retry.card.files = files;
      ServeBoot(retry, BootFixture());
      Check(!files.contains("/tryboot.txt") && retry.Install().changed && retry.card.files.contains("/pv000003/next.txt"), kName,
            "a failed start never reaching confirmation is retired on the fallback boot and another update succeeds");
    }
    if (fault.empty() || fault == "custom") {
      const auto &config = files.at("/config.txt");
      Check(result == TrialResult::Promoted && config.starts_with("start_file=pv000002/start4.elf\nfixup_file=pv000002/fixup4.dat\n") &&
                config.find("armstub=pv000002/armstub8-rpi4.bin") != std::string::npos && config.find("os_prefix=pv000002/a/") != std::string::npos &&
                config.find("cmdline=/cmdline.txt") != std::string::npos && files.at(root + "previous.txt") == before.at("/config.txt") &&
                !files.contains("/tryboot.txt") && after.Confirm("", "1.3.0", false) == TrialResult::Ordinary, kName, "only a proven trial promotes with backup");
      Check(fault != "custom" || config.find("hdmi_safe=1") != std::string::npos, kName, "display customizations stay active");
      Rig newer(nullptr, true);
      newer.card.files = files;
      ServeBoot(newer, BootFixture());
      Check(newer.Install().changed && newer.store.placed == NewKernel() && newer.card.files == files, kName, "same firmware after promotion returns to the ordinary kernel slots");
    } else {
      Check(result != TrialResult::Promoted && result != TrialResult::Repair && files.at("/config.txt") == before.at("/config.txt"), kName, "failed trial preserves the default");
    }
    for (const auto &[name, value] : before) {
      if (name != "/config.txt") {
        Check(files.at(name) == value, kName, "all other running files are retained");
      }
    }
  }
}

void TestBootUpdate() {
  using namespace prvsly::admin;
  const auto &archive = BootFixture();
  Check(archive.size() > prvsly::fetch::kReceiveBytes, kName, "the release fixture crosses network reads");
  Scratch stage;
  Rig rig(&stage);
  ServeBoot(rig, archive);
  const auto before = rig.card.files;
  const auto &job = rig.Install();
  rig.update.Tick(1002.0);
  Check(job.failure.reason == kReasonBootSwitchUnavailable && !job.changed && !job.running && rig.KernelStayed() && rig.card.files == before, kName,
        "an isolated complete generation cannot switch or restart");
  if (stage.folder.empty()) {
    Check(false, kName, "the isolated generation exists");
    return;
  }
  Check(prvsly::test::FileText((stage.folder / kKernelName).c_str()) == NewKernel() && stage.largest <= prvsly::fetch::kReceiveBytes, kName,
        "the staged kernel reads back exactly with bounded writes");
  for (const auto &entry : std::filesystem::recursive_directory_iterator(stage.folder)) {
    if (entry.is_regular_file()) {
      const auto name = entry.path().lexically_relative(stage.folder).string();
      const auto bytes = prvsly::test::FileText(entry.path().c_str());
      rig.card.Put("/" + name, bytes);
    }
  }
  Check(rig.card.files.at("/config.txt") == before.at("/config.txt") && rig.card.files.at("/cmdline.txt") == before.at("/cmdline.txt") &&
            rig.card.files.at("/overlays/bcm2712d0.dtbo").size() == 1000 * std::string_view{"overlays/bcm2712d0.dtbo"}.size(), kName,
        "local boost, command line and overlay paths survive");
  Rig same;
  same.card.files = rig.card.files;
  auto &config = same.card.files.at("/config.txt");
  config.replace(config.find("#os_prefix=kernel"), 17, "os_prefix=kernel/");
  ServeBoot(same, archive);
  Check(same.Install().changed && same.signature.checked_sums == same.sums && same.store.placed == NewKernel(), kName,
        "matching firmware with a local prefix and boost still takes the existing kernel path");
  // v0.2.0 and v0.2.1 used the same firmware, with the old name in a comment.
  for (const bool windows : {false, true}) {
    Rig older;
    older.card.files = same.card.files;
    auto &text = older.card.files.at("/config.txt");
    text.replace(text.find("The Cockpit's"), std::string_view{"The Cockpit's"}.size(), "The F12 menu's");
    if (windows) {
      for (auto pos = text.find('\n'); pos != std::string::npos; pos = text.find('\n', pos + 2)) {
        text.insert(pos, "\r");
      }
    }
    const auto original = older.card.files;
    ServeBoot(older, archive);
    Check(older.Install().changed && older.store.placed == NewKernel() && older.card.files == original, kName,
          "historical comments and line endings do not require a firmware switch");
  }
  Rig missing_tree;
  missing_tree.card.files = same.card.files;
  missing_tree.card.files.erase("/kernel/bcm2711-rpi-4-b.dtb");
  ServeBoot(missing_tree, archive);
  Check(missing_tree.Install().failure.reason == kReasonBootSwitchUnavailable && missing_tree.KernelStayed(), kName,
        "an incomplete tree in the prefix cannot pass as matching firmware");
  Rig stale;
  stale.card.files = same.card.files;
  stale.card.files.at("/kernel/bcm2712-rpi-500.dtb").front() ^= 1;
  ServeBoot(stale, archive);
  Check(stale.Install().failure.reason == kReasonBootSwitchUnavailable && stale.KernelStayed(), kName, "stale prefix tree prevents a kernel-only switch");
  Scratch local;
  Rig changed(&local);
  changed.card.files = same.card.files;
  changed.card.files.at("/config.txt") += "hdmi_safe=1\n";
  ServeBoot(changed, archive);
  Check(changed.Install().failure.reason == kReasonBootSwitchUnavailable && changed.KernelStayed(), kName, "unknown local settings never get overwritten");

  Check(!local.folder.empty() && prvsly::test::FileText((local.folder / "local-config.txt").c_str()) == changed.card.files.at("/config.txt"), kName,
        "an ambiguous configuration is retained byte for byte including the active prefix");

  for (const auto stop : {0U, stage.writes / 2, stage.writes - 1}) {
    Scratch target;
    target.stop = stop;
    Rig interrupted(&target);
    ServeBoot(interrupted, archive);
    const auto &failed = interrupted.Install();
    Check(failed.undone && failed.failure.reason == kReasonCannotCopy && target.folder.empty() && interrupted.KernelStayed() &&
              interrupted.card.files == before, kName, "a partial file write discards only the private generation");
    target.stop.reset();
    Check(interrupted.Install().failure.reason == kReasonBootSwitchUnavailable && !target.folder.empty(), kName, "a fresh job can stage after cleanup");
  }
  for (const auto damage : {"start4.elf", "kernel/bcm2712-rpi-500.dtb", "config.txt", "previously-pi5.img"}) {
    Scratch target;
    target.damage = damage;
    Rig corrupt(&target);
    ServeBoot(corrupt, archive);
    Check(corrupt.Install().undone && corrupt.KernelStayed() && target.folder.empty(), kName, "independent disk readback catches damage");
  }
}

/** @brief A missing or malformed asset cannot downgrade an update to the kernel-only path. */
void TestBootFailures() {
  using namespace prvsly::admin;
  Scratch stage;
  const auto &archive = BootFixture();
  const auto reject = [&stage](Rig &rig) {
    Check(!rig.Install().failure.reason.empty() && rig.KernelStayed() && rig.store.begins == 0 && stage.begins == 0, kName,
          "invalid or unbound firmware fails before all writes");
  };
  const auto malformed = [&](std::string bytes) {
    Rig rig(&stage);
    ServeBoot(rig, bytes);
    reject(rig);
  };
  // Each malformed archive has a matching entry in SHA256SUMS.
  malformed(std::string{archive}.replace(0, 1, "/"));
  malformed(std::string{archive}.replace(156, 1, "2"));
  malformed(std::string{archive}.replace(148, 1, "8"));
  malformed(std::string{archive}.replace(124, 1, "9"));
  malformed(std::string{archive}.replace(archive.size() - 1, 1, "x"));
  malformed(std::string{archive}.replace(512 + 1000 * std::string_view{"COPYING.linux"}.size(), 1, "x"));
  malformed(std::string{archive}.replace(archive.find("arm_boost=1"), 1, "x"));
  malformed(archive.substr(0, archive.size() / 2));
  malformed({});
  Rig missing(&stage);
  ServeBoot(missing, archive, false);
  reject(missing);
  Rig unsigned_file(&stage);
  ServeBoot(unsigned_file, archive, true, false);
  reject(unsigned_file);
  Rig duplicate(&stage);
  ServeBoot(duplicate, archive, true, true, true);
  reject(duplicate);
  Rig signature(&stage);
  ServeBoot(signature, archive);
  signature.signature.verifies = false;
  reject(signature);
  const auto url = std::string{kFolder} + "previously-boot.tar";
  auto tampered = archive;
  tampered.at(512) ^= 1;
  Rig altered(&stage);
  ServeBoot(altered, archive);
  altered.transport.answers[url] = OkResponse(tampered);
  reject(altered);
  Rig truncated(&stage);
  ServeBoot(truncated, archive);
  truncated.transport.answers[url] = OkResponse(archive.substr(0, 512));
  reject(truncated);
  for (const auto path : {"/config.txt", "/cmdline.txt"}) {
    Rig missing_setting(&stage);
    ServeBoot(missing_setting, archive);
    missing_setting.card.files.erase(path);
    reject(missing_setting);
  }
  Rig full(&stage);
  stage.free_bytes = 1;
  ServeBoot(full, archive);
  const auto &failed = full.Install();
  Check(failed.failure.reason == kReasonNoRoom && failed.failure.with_room && failed.failure.needed > archive.size() && stage.begins == 0 && full.KernelStayed(),
        kName, "no room fails before the first write");
  stage.free_bytes = 1024 * 1024;
  Rig swapped(&stage);
  ServeBoot(swapped, archive);
  stage.on_begin = [&] { swapped.transport.answers[url] = OkResponse(tampered); };
  Check(swapped.Install().undone && swapped.KernelStayed() && stage.folder.empty(), kName, "revalidate the second transfer against the first");
  stage.on_begin = {};
  Rig cut(&stage);
  ServeBoot(cut, archive);
  cut.transport.answers[std::string{kKernelStorage}] = OkResponse(NewKernel().substr(1));
  Check(cut.Install().undone && cut.KernelStayed() && stage.folder.empty(), kName, "an incomplete kernel discards all staged firmware");
  stage.refuse_cleanup = true;
  const auto &dirty = cut.Install();
  Check(!dirty.undone && dirty.failure.reason == "setup.boot-cleanup-failed" && cut.KernelStayed(), kName, "report failed cleanup without claiming rollback");
  Check(cut.Install().failure.reason == kReasonCannotCopy && cut.KernelStayed(), kName, "a dirty generation cannot be reused");
}

/** @brief Checks a kernel whose digest is not the one the signed list names. */
void TestABadDigest() {
  Rig rig;
  std::string tampered = NewKernel();
  tampered[100] = static_cast<char>(tampered[100] ^ 1);
  rig.transport.answers[std::string{kKernelStorage}] = OkResponse(tampered);
  const JobRecord &record = rig.Install();
  Check(rig.KernelStayed() && rig.store.discards == 1, kName, "a kernel with another digest is dropped and the one that runs stays");
  Check(!record.running && record.failure.reason == prvsly::admin::kReasonNotWhatWasExpected && record.failure.value == kKernelName, kName,
        "the install ends setup.not-what-was-expected, naming the kernel");
}

/** @brief Checks a list whose signature does not verify. */
void TestABadSignature() {
  Rig rig;
  rig.signature.verifies = false;
  const JobRecord &record = rig.Install();
  Check(rig.KernelStayed() && rig.store.begins == 0, kName, "with a signature that does not verify, no byte of the kernel is downloaded");
  Check(record.failure.reason == prvsly::admin::kReasonNotWhatWasExpected && record.failure.value == "SHA256SUMS", kName, "the install ends setup.not-what-was-expected, naming SHA256SUMS");
}

/** @brief Checks a list that names no digest for this board's kernel, though it is signed. */
void TestAListWithoutThisKernel() {
  Rig rig;
  rig.sums = HexDigest(NewKernel()) + "  previously-pi4.img\n";
  rig.transport.answers[std::string{kFolder} + "SHA256SUMS"] = OkResponse(rig.sums);
  rig.SetList(R"([{"tag_name":"v1.3.0","assets":[)" + Asset(kKernelName, NewKernel().size()) + "," + Asset("SHA256SUMS", rig.sums.size()) + "," + Asset("SHA256SUMS.sig", 3) + "]}]");
  const JobRecord &record = rig.Install();
  Check(rig.KernelStayed() && record.failure.reason == prvsly::admin::kReasonNotWhatWasExpected, kName, "a signed list without this board's kernel installs nothing");
}

/** @brief Checks a download that ends before the kernel is whole. */
void TestAnInterruptedDownload() {
  Rig rig;
  const std::string whole = OkResponse(NewKernel());
  rig.transport.answers[std::string{kKernelStorage}] = whole.substr(0, whole.size() - NewKernel().size() / 2);
  const JobRecord &record = rig.Install();
  Check(rig.KernelStayed() && rig.store.discards == 1 && rig.store.commits == 0, kName, "a kernel cut off half way is dropped and the one that runs stays");
  Check(record.failure.reason == prvsly::admin::kReasonCannotFetch && record.failure.value == kKernelName && !record.running, kName, "the install ends setup.cannot-fetch, naming the kernel");
  rig.transport.answers[std::string{kKernelStorage}] = OkResponse(NewKernel().substr(1));
  static_cast<void>(rig.Install());
  Check(rig.KernelStayed() && rig.update.Record()->failure.reason == prvsly::admin::kReasonCannotFetch, kName, "a kernel shorter than GitHub states is dropped too");
  rig.transport.answers.erase(std::string{kFolder} + "SHA256SUMS.sig");
  static_cast<void>(rig.Install());
  Check(rig.update.Record()->failure.value == "SHA256SUMS.sig" && rig.store.begins == 2, kName, "a signature that cannot be downloaded ends the install before the kernel");
}

/** @brief Checks an install where nothing newer than the build that runs is published. */
void TestNothingNewer() {
  Rig rig;
  rig.SetList(R"([{"tag_name":"v1.2.2","assets":[]},{"tag_name":"v1.2.3-test","prerelease":true,"assets":[]}])");
  const JobRecord &record = rig.Install();
  Check(rig.KernelStayed() && rig.transport.asked.size() == 1, kName, "where the newest release is the one that runs, nothing but the list is asked");
  Check(record.failure.reason == prvsly::admin::kReasonToolIsCurrent && record.failure.value == "1.2.3-test", kName, "the install ends setup.tool-is-current with the newest version");
  Check(rig.update.Known().size() == 2, kName, "and the list is kept for the page");
}

/** @brief Checks an install where GitHub does not answer with a list. */
void TestNoList() {
  for (const std::string &answer : {StatusResponse(403), OkResponse(R"({"message":"API rate limit exceeded"})")}) {
    Rig rig;
    rig.transport.answers[std::string{prvsly::admin::kReleaseListAddress}] = answer;
    const JobRecord &record = rig.Install();
    Check(rig.KernelStayed() && record.failure.reason == prvsly::admin::kReasonCannotAskAboutReleases && rig.update.Known().empty(), kName,
          "a refusal or an answer that is no list ends the install setup.cannot-ask-about-releases");
  }
  Rig unreachable;
  unreachable.transport.answers.clear();
  Check(unreachable.Install().failure.reason == prvsly::admin::kReasonCannotAskAboutReleases, kName, "so does a GitHub that cannot be reached");
}

/** @brief Checks that a kernel already on its way through the upload is not mixed with the download. */
void TestAnUploadUnderWay() {
  Rig rig;
  const bool begun = rig.blocks.Begin();
  const JobRecord &record = rig.Install();
  Check(begun && rig.store.begins == 1 && rig.store.placed.empty() && rig.blocks.Busy(), kName, "while an upload is on its way, the install writes nothing and leaves the upload alone");
  Check(record.failure.reason == prvsly::admin::kReasonOneAtATime, kName, "the install ends setup.one-at-a-time");
}

/** @brief Checks the lookup: what it learns, its floor, and that a runner that is busy holds it back. */
void TestTheLookup() {
  Rig rig;
  rig.update.AskToLook(100.0);
  rig.update.Tick(100.0);
  Check(rig.update.Known().size() == 2 && rig.update.NewerThanInstalled(rig.update.Known().front().version) && rig.transport.asked.size() == 1, kName,
        "a lookup reads the list, and 1.3.0 is newer than 1.2.3-test");
  rig.update.AskToLook(110.0);
  rig.update.Tick(110.0);
  Check(rig.transport.asked.size() == 1, kName, "a lookup asked within 20 seconds of the last asks nothing");
  rig.update.AskToLook(120.0);
  rig.update.Tick(120.0);
  Check(rig.transport.asked.size() == 2, kName, "one asked 20 seconds later asks again");
  rig.transport.answers.clear();
  rig.update.AskToLook(200.0);
  rig.update.Tick(200.0);
  Check(rig.update.Known().size() == 2, kName, "a lookup that learns nothing keeps what was known");

  BusyRunner busy;
  FixedPlatform platform;
  MemoryTransport transport;
  ReleaseUpdate held{platform, ReleaseUpdating{.transport = &transport, .runner = &busy, .kernel_name = kKernelName}};
  Check(held.AskToInstall(0.0) && !held.AskToInstall(1.0), kName, "a second install is refused while the first is asked for");
  held.Tick(2.0);
  Check(transport.asked.empty() && held.Record()->running, kName, "while the runner runs another job, the install waits, running");
}

/** @brief Checks the watch: it looks at once, then only when the list it read is an hour old, at most every five minutes, and never installs. */
void TestTheWatch() {
  Rig rig;
  rig.update.Watch(0.0);
  rig.update.Tick(0.0);
  Check(rig.transport.asked.size() == 1 && rig.update.Known().size() == 2, kName, "the first watch looks at once");
  rig.update.Watch(3599.0);
  rig.update.Tick(3599.0);
  Check(rig.transport.asked.size() == 1, kName, "a list younger than an hour is not read again");
  rig.update.Watch(3600.0);
  rig.update.Tick(3600.0);
  Check(rig.transport.asked.size() == 1, kName, "nor within five minutes of the last watch");
  rig.update.Watch(3899.0);
  rig.update.Tick(3899.0);
  Check(rig.transport.asked.size() == 2, kName, "the first watch after the hour reads it again");
  rig.transport.answers.clear();
  rig.update.Watch(7499.0);
  rig.update.Tick(7499.0);
  rig.update.Watch(7799.0);
  rig.update.Tick(7799.0);
  Check(rig.transport.asked.size() == 4, kName, "a lookup that learns nothing is tried again at the next watch");
  Check(rig.update.Record() == nullptr && rig.KernelStayed(), kName, "watching never installs");
}

}  // namespace

int main() {
  TestAnInstallThatGoesThrough();
  TestNoRestartWithoutAStartableKernel();
  TestBootUpdate();
  TestStockProfiles();
  TestProductionTrial();
  TestPi4Firmware();
  TestBootFailures();
  TestABadDigest();
  TestABadSignature();
  TestAListWithoutThisKernel();
  TestAnInterruptedDownload();
  TestNothingNewer();
  TestNoList();
  TestAnUploadUnderWay();
  TestTheLookup();
  TestTheWatch();
  return prvsly::test::Finish();
}
