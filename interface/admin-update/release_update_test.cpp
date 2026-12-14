/**
 * @file release_update_test.cpp
 * @brief Tests the lookup and the install of a release (`release_update.hpp`) against a GitHub kept in memory: the kernel goes in place and the machine restarts only where it arrived whole, has the digest the signed list names, and the list's signature verifies; anything else leaves the kernel that runs; and the watch that looks on the machine's own.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/testing/check.hpp"
#include "core/testing/hex_string.hpp"
#include "interface/admin-crypto/sha256.hpp"
#include "interface/admin-disks/disk_reasons.hpp"
#include "interface/admin-fetch/memory_transport.hpp"
#include "interface/admin-frame/fixed_platform.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-kernel/kernel_blocks.hpp"
#include "interface/admin-kernel/memory_kernel_store.hpp"
#include "interface/admin-update/release_update.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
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

/** @brief Everything an update stands on, with a GitHub that holds release 1.3.0, whole and signed. */
struct Rig {
  FixedPlatform platform{};                    ///< The machine, at `1.2.3-test`, a test build.
  MemoryTransport transport{};                 ///< GitHub.
  MemoryKernelStore store{};                   ///< The card's kernel.
  KernelBlocks blocks{store};                  ///< The kernel on its way, which an upload would share.
  FakeSignature signature{};                   ///< The release key's check; verifies by default.
  FakeStartCheck start_check{};                ///< The check before the restart; passes by default.
  std::string sums = HexDigest(NewKernel()) + "  " + std::string{kKernelName} + "\n";  ///< The release's `SHA256SUMS`, naming the new kernel's digest.
  /// The update under test.
  ReleaseUpdate update{platform, ReleaseUpdating{.transport = &transport, .signature = &signature, .kernel = &blocks, .start_check = &start_check, .kernel_name = kKernelName}};

  /** @brief GitHub with release 1.3.0, whose kernel is redirected to GitHub's storage, and the older 1.2.0. */
  Rig() {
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

/** @brief Existing kernel-only clients must still verify the entire new signed list, including the archive line. */
void TestSignedBootArchiveCompatibility() {
  Rig rig;
  rig.sums = HexDigest("pi4") + "  previously-pi4.img\n" + rig.sums + HexDigest("boot") + "  previously-boot.tar\n";
  rig.transport.answers[std::string{kFolder} + "SHA256SUMS"] = OkResponse(rig.sums);
  rig.SetList(R"([{"tag_name":"v1.3.0","assets":[)" + Asset("previously-pi4.img", 3) + "," + Asset(kKernelName, NewKernel().size()) + "," +
              Asset("previously-boot.tar", 4) + "," + Asset("SHA256SUMS", rig.sums.size()) + "," + Asset("SHA256SUMS.sig", 3) + "]}]");
  const JobRecord &record = rig.Install();
  Check(record.changed && rig.signature.checked_sums == rig.sums && rig.store.placed == NewKernel(), kName,
        "an extra signed boot archive leaves the kernel update readable");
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
  TestSignedBootArchiveCompatibility();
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
