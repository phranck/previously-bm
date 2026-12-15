/**
 * @file release_update.cpp
 * @brief The machine's own release and the newer ones on GitHub: see `release_update.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "interface/admin-update/release_update.hpp"

#include "core/text/text_line.hpp"
#include "interface/admin-disks/disk_reasons.hpp"
#include "interface/admin-fetch/kept_body.hpp"
#include "interface/admin-frame/reasons.hpp"
#include "interface/admin-update/release_sums.hpp"

#include <span>
#include <utility>

namespace prvsly::admin {

namespace {

/** @brief The sink of a kernel's download: it goes to the kernel on its way, and is counted and hashed as it arrives. */
class KernelDownload final : public fetch::BodySink {
public:
  /**
   * @brief A download into the kernel on its way, which is begun.
   * @param blocks The kernel on its way; it outlives the download.
   * @param record The install's record, whose part counts the bytes; it outlives the download.
   */
  KernelDownload(KernelBlocks &blocks, JobRecord &record) : m_pBlocks(&blocks), m_pRecord(&record) {}

  /**
   * @brief Hands the next piece on, and counts and hashes it.
   * @param piece The piece.
   * @return `true`, always: the fetch's `most_bytes` stops a kernel that is too long.
   */
  bool Take(std::span<const std::uint8_t> piece) override {
    m_pBlocks->Take(std::span<const char>(reinterpret_cast<const char *>(piece.data()), piece.size()));  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the kernel's bytes as the store takes them
    m_Hash.Update(piece);
    m_nBytes += piece.size();
    m_pRecord->part_done = m_nBytes;
    return true;
  }

  /**
   * @brief The bytes that arrived.
   * @return Their count; `0` before the first piece.
   */
  [[nodiscard]] std::uint64_t Bytes() const { return m_nBytes; }

  /**
   * @brief The digest of the bytes that arrived.
   * @return Their SHA-256.
   */
  [[nodiscard]] crypto::Sha256Digest Digest() { return m_Hash.Finish(); }

private:
  KernelBlocks *m_pBlocks;    ///< The kernel on its way; never null.
  JobRecord *m_pRecord;       ///< The install's record; never null.
  crypto::Sha256 m_Hash;      ///< The digest of the bytes so far.
  std::uint64_t m_nBytes = 0; ///< The bytes so far; `0` at the start.
};

/**
 * @brief The first of a release's files an install needs that it lacks.
 * @param release A release that lacks its kernel, its `SHA256SUMS` or its `SHA256SUMS.sig`.
 * @param kernel_name This board's kernel.
 * @return The name of the kernel, `SHA256SUMS` or `SHA256SUMS.sig`, in that order.
 */
std::string_view MissingFile(const Release &release, std::string_view kernel_name) {
  if (!release.kernel) {
    return kernel_name;
  }
  return release.sums ? kReleaseSignatureName : kReleaseSumsName;
}

}  // namespace

void ReleaseUpdate::UpdateJob::Work() {
  if (m_bInstall) {
    m_pUpdate->Install();
  } else {
    m_pUpdate->Look();
  }
}

ReleaseUpdate::ReleaseUpdate(Platform &platform, ReleaseUpdating updating) : m_pPlatform(&platform), m_Updating(updating) {}

bool ReleaseUpdate::NewerThanInstalled(const ReleaseVersion &version) const {
  const std::optional<ReleaseVersion> installed = Installed();
  return installed.has_value() && NewerThan(version, *installed);
}

void ReleaseUpdate::AskToLook(double now) {
  if (m_bInstallPending || m_Record.running || (m_LookedAt && now - *m_LookedAt < kLookupSoonestSeconds)) {
    return;
  }
  m_LookedAt = now;
  m_bLookPending = true;
}

void ReleaseUpdate::Watch(double now) {
  if (m_WatchedAt && now - *m_WatchedAt < kWatchEverySeconds) {
    return;
  }
  m_WatchedAt = now;
  if (!m_ReadAt || now - *m_ReadAt >= kReleasesFreshSeconds) {
    AskToLook(now);
  }
}

bool ReleaseUpdate::AskToInstall(double now) {
  if (m_bInstallPending || m_Record.running) {
    return false;
  }
  m_Record = JobRecord::Begun(kJobUpdateTool, nullptr, kStepToolPackage, m_Starts.Next(now));
  m_Record.step_count = kUpdateSteps;
  m_Record.doing = kDoingFetching;
  m_LookedAt = now;
  m_dNow = now;
  m_bInstallPending = true;
  return true;
}

void ReleaseUpdate::ReportTrial(TrialResult result, double now) {
  if (result == TrialResult::Ordinary) {
    return;
  }
  m_Record = JobRecord::Begun(kJobUpdateTool, nullptr, kStepNewestTool, m_Starts.Next(now));
  m_Record.step_number = kUpdateSteps;
  m_Record.step_count = kUpdateSteps;
  if (result == TrialResult::Promoted) {
    m_Record.changed = true;
    m_Record.Succeed(now);
    return;
  }
  m_Record.undone = result == TrialResult::Reverted;
  m_Record.Fail(JobFailure::Of(m_Record.undone ? "setup.boot-reverted" : "setup.boot-repair"), now);
}

void ReleaseUpdate::Tick(double now) {
  m_dNow = now;
  // The restart comes a tick after the install that set it, so the page's poll in between still reads the record.
  if (m_bRestartDue) {
    Restart(now);
    return;
  }
  if (m_bInstallPending) {
    m_bInstallPending = !Start(m_Install);
  } else if (m_bLookPending) {
    m_bLookPending = !Start(m_Lookup);
  }
}

void ReleaseUpdate::Restart(double now) {
  m_bRestartDue = false;
  if (m_Updating.start_check != nullptr && !m_Updating.start_check->KernelStartable()) {
    if (m_Updating.isolated != nullptr && m_Updating.isolated->Pending()) {
      m_Record.changed = false;
      m_Record.undone = m_Updating.isolated->Discard();
    }
    if (m_Updating.kernel != nullptr) {
      m_Updating.kernel->HoldTrial(false);
    }
    m_Record.Fail(JobFailure::Of(kReasonKernelNotStartable), now);
    Log("Release install: the new kernel is in place, but the place config.txt names holds no kernel that starts, so the machine is not restarted");
    return;
  }
  if (m_Updating.isolated != nullptr && m_Updating.isolated->Pending() && !m_Updating.isolated->Arm()) {
    m_Record.changed = false;
    m_Record.undone = m_Updating.isolated->Discard();
    if (m_Updating.kernel != nullptr) {
      m_Updating.kernel->HoldTrial(false);
    }
    m_Record.Fail(JobFailure::OfValue(m_Record.undone ? kReasonBootSwitchUnavailable : "setup.boot-cleanup-failed", kFailureKeyName, kBootArchiveName), now);
    return;
  }
  Log("Release install: restarting into the new kernel");
  m_pPlatform->Power(PowerAction::kRestart);
}

bool ReleaseUpdate::Start(Job &job) {
  if (m_Updating.runner == nullptr) {
    job.Work();
    return true;
  }
  return m_Updating.runner->Begin(job);
}

fetch::Transport &ReleaseUpdate::Transport() { return m_Updating.transport != nullptr ? *m_Updating.transport : m_NoTransport; }

void ReleaseUpdate::Log(std::string_view line) const {
  if (m_Updating.log != nullptr) {
    m_Updating.log->Write(line);
  }
}

bool ReleaseUpdate::FetchList() {
  fetch::KeptBody body;
  const fetch::FetchRequest request{.address = kReleaseListAddress,
                                    .hosts = kReleaseHosts,
                                    .accept = kReleaseListAccept,
                                    .most_bytes = kReleaseListBytesMax,
                                    .silence_seconds = kUpdateSilenceSeconds};
  const fetch::FetchResult result = fetch::Fetch(Transport(), request, body);
  std::optional<std::vector<Release>> releases{};
  if (result.outcome == fetch::FetchOutcome::kDone) {
    releases = ReadReleaseList(body.Text(), ReleaseReading{.kernel_name = m_Updating.kernel_name, .prereleases = m_pPlatform->Facts().test_build});
  }
  TextLine line;
  line << "Release lookup: " << fetch::OutcomeName(result.outcome) << ", status " << result.status << ", " << result.bytes << " bytes";
  if (!releases) {
    line << ", no list read";
    Log(line.View());
    return false;
  }
  m_Known = std::move(*releases);
  m_ReadAt = m_dNow;
  line << ", " << m_Known.size() << " releases";
  if (!m_Known.empty()) {
    line << ", newest " << VersionText(m_Known.front().version);
  }
  Log(line.View());
  return true;
}

void ReleaseUpdate::Look() { static_cast<void>(FetchList()); }

JobFailure ReleaseUpdate::FailureNaming(std::string_view reason, std::string_view key, std::string value) {
  m_FailureValue = std::move(value);
  return JobFailure::OfValue(reason, key, m_FailureValue);
}

bool ReleaseUpdate::FetchSmall(const ReleaseAsset &asset, std::uint64_t bytes_max, std::vector<std::uint8_t> &out) {
  fetch::KeptBody body;
  const fetch::FetchRequest request{.address = asset.address, .hosts = kReleaseHosts, .most_bytes = bytes_max, .silence_seconds = kUpdateSilenceSeconds};
  const fetch::FetchResult result = fetch::Fetch(Transport(), request, body);
  if (result.outcome != fetch::FetchOutcome::kDone || body.bytes.size() != asset.size) {
    return false;
  }
  out = std::move(body.bytes);
  return true;
}

JobFailure ReleaseUpdate::ChooseRelease(ReleaseVersion &version, ReleaseAsset &kernel, crypto::Sha256Digest &digest) {
  if (!FetchList()) {
    return JobFailure::Of(kReasonCannotAskAboutReleases);
  }
  if (m_Known.empty() || !NewerThanInstalled(m_Known.front().version)) {
    return FailureNaming(kReasonToolIsCurrent, kFailureKeyVersion, m_Known.empty() ? std::string{InstalledText()} : VersionText(m_Known.front().version));
  }
  const Release &newest = m_Known.front();
  if (!newest.kernel || !newest.sums || !newest.signature) {
    return FailureNaming(kReasonCannotFetch, kFailureKeyName, std::string{MissingFile(newest, m_Updating.kernel_name)});
  }
  const ReleaseAsset sums_file = *newest.sums;
  const ReleaseAsset signature_file = *newest.signature;
  kernel = *newest.kernel;
  version = newest.version;
  std::vector<std::uint8_t> sums{};
  if (!FetchSmall(sums_file, kReleaseSumsBytesMax, sums)) {
    return FailureNaming(kReasonCannotFetch, kFailureKeyName, std::string{kReleaseSumsName});
  }
  std::vector<std::uint8_t> signature{};
  if (!FetchSmall(signature_file, kReleaseSignatureBytesMax, signature)) {
    return FailureNaming(kReasonCannotFetch, kFailureKeyName, std::string{kReleaseSignatureName});
  }
  m_Record.doing = kDoingChecking;
  const std::string_view sums_text{reinterpret_cast<const char *>(sums.data()), sums.size()};  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): the list's bytes as text
  const std::optional<crypto::Sha256Digest> listed = ListedDigest(sums_text, m_Updating.kernel_name);
  if (m_Updating.signature == nullptr || !m_Updating.signature->Verifies(sums, signature) || !listed) {
    return FailureNaming(kReasonNotWhatWasExpected, kFailureKeyName, std::string{kReleaseSumsName});
  }
  digest = *listed;
  const auto boot_digest = ListedDigest(sums_text, kBootArchiveName);
  if (!newest.boot_listed && !boot_digest) {
    return {};  // A legacy release has neither the asset nor a digest.
  }
  if (!newest.boot || !boot_digest) {
    return FailureNaming(kReasonNotWhatWasExpected, kFailureKeyName, std::string{kBootArchiveName});
  }
  if (m_Updating.kernel != nullptr && m_Updating.kernel->Busy()) {
    return JobFailure::Of(kReasonOneAtATime);
  }
  const auto expected = VersionText(version);
  const BootRelease candidate{.version = expected, .archive = *newest.boot, .archive_digest = *boot_digest, .kernel = kernel, .kernel_digest = digest, .kernel_name = m_Updating.kernel_name};
  auto *const blocks = m_Updating.kernel;
  if (blocks != nullptr) {
    blocks->HoldTrial(true);
  }
  const auto result = CheckBootUpdate(candidate, Transport(), m_Updating.card, m_Updating.isolated, m_Record);
  if (blocks != nullptr && (m_Updating.isolated == nullptr || !m_Updating.isolated->Pending())) {
    blocks->HoldTrial(false);
  }
  return result;
}

JobFailure ReleaseUpdate::PlaceKernel(const ReleaseAsset &kernel, const crypto::Sha256Digest &digest) {
  KernelBlocks *const blocks = m_Updating.kernel;
  if (blocks != nullptr && blocks->Busy()) {
    return JobFailure::Of(kReasonOneAtATime);
  }
  const std::string name{m_Updating.kernel_name};
  if (blocks == nullptr || !blocks->Begin()) {
    return FailureNaming(kReasonCannotFetch, kFailureKeyName, name);
  }
  m_Record.doing = kDoingFetching;
  m_Record.part_done = 0;
  m_Record.part_of = kernel.size;
  KernelDownload download(*blocks, m_Record);
  const fetch::FetchRequest request{.address = kernel.address, .hosts = kReleaseHosts, .most_bytes = kernel.size, .silence_seconds = kUpdateSilenceSeconds};
  const fetch::FetchResult result = fetch::Fetch(Transport(), request, download);
  if (result.outcome != fetch::FetchOutcome::kDone || download.Bytes() != kernel.size) {
    blocks->Abandon();
    return FailureNaming(kReasonCannotFetch, kFailureKeyName, name);
  }
  m_Record.doing = kDoingChecking;
  if (download.Digest() != digest) {
    blocks->Abandon();
    return FailureNaming(kReasonNotWhatWasExpected, kFailureKeyName, name);
  }
  m_Record.step = kStepNewestTool;
  m_Record.step_number = m_Record.step_count;
  m_Record.doing = kDoingInstalling;
  if (!blocks->Finish()) {
    return FailureNaming(kReasonCannotFetch, kFailureKeyName, name);
  }
  return {};
}

void ReleaseUpdate::Install() {
  ReleaseVersion version{};
  ReleaseAsset kernel{};
  crypto::Sha256Digest digest{};
  JobFailure failure = ChooseRelease(version, kernel, digest);
  if (failure.reason.empty()) {
    if (m_Updating.isolated != nullptr && m_Updating.isolated->Pending()) {
      m_Record.step = kStepNewestTool;
      m_Record.step_number = m_Record.step_count;
      m_Record.doing = kDoingInstalling;
      m_Record.part_done = kernel.size;
      m_Record.part_of = kernel.size;
    } else {
      failure = PlaceKernel(kernel, digest);
    }
  }
  TextLine line;
  line << "Release install of " << (kernel.address.empty() ? std::string{"no release"} : VersionText(version)) << ": ";
  if (!failure.reason.empty()) {
    line << failure.reason;
    if (!failure.value.empty()) {
      line << " (" << failure.value << ")";
    }
    if (failure.reason == kReasonBootSwitchUnavailable) {
      line << " (firmware trial unavailable)";
    }
    m_Record.Fail(failure, m_dNow);
    Log(line.View());
    return;
  }
  // The record runs on until the restart, so the page shows the install until the machine goes away.
  m_Record.changed = true;
  m_bRestartDue = true;
  line << kernel.size << " bytes in place";
  Log(line.View());
}

}  // namespace prvsly::admin
