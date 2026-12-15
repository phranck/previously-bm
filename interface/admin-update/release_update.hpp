/**
 * @file release_update.hpp
 * @brief The machine's own release and the newer ones on GitHub: what is known of them, the lookup that learns it, and the install that puts the newest in place and restarts into it.
 *
 * A lookup asks GitHub for the list of releases (`kReleaseListAddress`) and
 * keeps what `ReadReleaseList()` makes of it. Lookups have a floor under
 * them, `kLookupSoonestSeconds`, whoever asks, as the Python admin's
 * `SOONEST_SECONDS` has it, because an address may ask GitHub sixty times an
 * hour. A machine set to look on its own (`UpdateChoice`) asks through
 * `Watch()`, as the Python admin's watch does; it never installs on its own.
 *
 * An install is the Python admin's `update-tool` job, in its two steps.
 * `tool-package` asks for the list afresh, takes the newest release, and
 * goes no further where it is not newer than the build that runs. It
 * downloads the release's `SHA256SUMS` and `SHA256SUMS.sig`, and goes no
 * further where the signature does not verify with the release key
 * (`ReleaseSignature`) or the list names no digest for this board's kernel.
 * If a signed boot archive is present, its complete inventory and the installed
 * files are checked first. Only unchanged firmware permits a kernel-only install.
 * It then downloads the kernel into the slot that does not start, through
 * the kernel on its way to the card (`KernelBlocks`), which an upload through
 * `POST /api/kernel` shares, so only one kernel is written at a time.
 * `newest-tool` puts the kernel in place, only where it arrived whole and has
 * the digest the signed list names; anything else drops it, and the kernel
 * that runs stays. Once it is in place, the next `Tick()` restarts the
 * machine into it, where the place `config.txt` names holds a kernel
 * (`StartCheck`). The record stays running until then, so the page shows the
 * install until the machine goes away, and the build that answers after the
 * restart is the new one.
 *
 * Each job waits on the network, so on the Pi it runs in a task of its own
 * (`JobRunner`) while the admin goes on answering; without a runner, the next
 * `Tick()` runs it. Pure but for the transport, the runner, the signature
 * check and the store it is given, so `release_update_test.cpp` tests it on
 * the host.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_INTERFACE_ADMIN_UPDATE_RELEASE_UPDATE_HPP_
#define PRVSLY_INTERFACE_ADMIN_UPDATE_RELEASE_UPDATE_HPP_

#include "interface/admin-crypto/sha256.hpp"
#include "interface/admin-disks/job_record.hpp"
#include "interface/admin-fetch/fetch.hpp"
#include "interface/admin-fetch/no_transport.hpp"
#include "interface/admin-frame/connection.hpp"
#include "interface/admin-frame/job_runner.hpp"
#include "interface/admin-frame/platform.hpp"
#include "interface/admin-frame/start_check.hpp"
#include "interface/admin-kernel/kernel_blocks.hpp"
#include "interface/admin-update/boot_trial.hpp"
#include "interface/admin-update/boot_update.hpp"
#include "interface/admin-update/release_list.hpp"
#include "interface/admin-update/release_signature.hpp"
#include "interface/admin-update/release_version.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace prvsly::admin {

/// The least time between two lookups, whoever asks for one: `20` seconds, as the Python admin's `SOONEST_SECONDS`.
inline constexpr double kLookupSoonestSeconds = 20.0;

/// How old what is known of the releases may be before a machine that looks on its own asks again: `3600` seconds, as the Python admin's `FRESH_SECONDS`, one of the sixty requests an address may make to GitHub in that time.
inline constexpr double kReleasesFreshSeconds = 3600.0;

/// How often a machine that looks on its own sees whether what it knows has grown old: every `300` seconds, as the Python admin's `TICK_SECONDS`, so a machine whose network came up after it started learns of the releases within minutes.
inline constexpr double kWatchEverySeconds = 300.0;

/// How long GitHub may stay silent before a fetch of the update gives up: `60` seconds, as a download of software waits.
inline constexpr unsigned kUpdateSilenceSeconds = 60;

/// The job an install is, as the record names it: `"update-tool"`, the Python admin's `UPDATE_TOOL`.
inline constexpr std::string_view kJobUpdateTool = "update-tool";

/// The install's first step: `"tool-package"`, which finds the newest release and downloads its kernel.
inline constexpr std::string_view kStepToolPackage = "tool-package";

/// The install's second step: `"newest-tool"`, which puts the kernel in place and restarts into it.
inline constexpr std::string_view kStepNewestTool = "newest-tool";

/// How many steps an install takes: `2`, `kStepToolPackage` and `kStepNewestTool`.
inline constexpr std::int64_t kUpdateSteps = 2;

/// What the first step does while it downloads, as the page's `installer.doing.fetching` says it.
inline constexpr std::string_view kDoingFetching = "fetching";

/// What it does while it compares the kernel with the signed digest, as `installer.doing.checking` says it.
inline constexpr std::string_view kDoingChecking = "checking";

/// What the second step does, as `installer.doing.installing` says it.
inline constexpr std::string_view kDoingInstalling = "installing";

/// The reason of an install whose newest release is no newer than the build that runs: `setup.tool-is-current`, with `version`.
inline constexpr std::string_view kReasonToolIsCurrent = "setup.tool-is-current";

/// The reason of an install that could not read GitHub's list: `setup.cannot-ask-about-releases`.
inline constexpr std::string_view kReasonCannotAskAboutReleases = "setup.cannot-ask-about-releases";

/// The member of `setup.tool-is-current` that names the newest release: `"version"`.
inline constexpr std::string_view kFailureKeyVersion = "version";

/// The member of `setup.cannot-fetch` and `setup.not-what-was-expected` that names the file: `"name"`.
inline constexpr std::string_view kFailureKeyName = "name";

/** @brief What the update stands on; each outlives it. */
struct ReleaseUpdating {
  fetch::Transport *transport = nullptr;  ///< The DNS and TLS of the fetches; `nullptr` by default, a transport that is never ready, so a lookup learns nothing and an install ends `setup.cannot-ask-about-releases`.
  JobRunner *runner = nullptr;            ///< Where a lookup and an install wait on the network; `nullptr` by default, the next `Tick()`.
  ReleaseSignature *signature = nullptr;  ///< The check of a release's signature; `nullptr` by default, which verifies nothing, so every install ends `setup.not-what-was-expected`.
  DiskStore *card = nullptr;              ///< Read-only boot inventory through FileBytes and ReadAt.
  BootStage *isolated = nullptr;          ///< Exclusive generation for a one-shot firmware trial.
  KernelBlocks *kernel = nullptr;         ///< The kernel on its way to the card, which the upload shares; `nullptr` by default, where no kernel can be written, so an install ends `setup.cannot-fetch`.
  StartCheck *start_check = nullptr;      ///< Asked before the restart into the new kernel; `nullptr` by default, which asks nothing.
  LogSink *log = nullptr;                 ///< Where a line about each lookup and install goes; `nullptr` by default, nowhere.
  std::string_view kernel_name{};         ///< This board's kernel among a release's files, such as `previously-pi5.img`; empty by default, which finds none.
};

/** @brief What is known of the releases, and the one lookup and install at a time. */
class ReleaseUpdate {
public:
  /**
   * @brief Nothing known and nothing asked.
   * @param platform The machine, whose version is the one installed, whose build decides whether prereleases count, and which the install restarts; it outlives the update.
   * @param updating What the update stands on.
   */
  ReleaseUpdate(Platform &platform, ReleaseUpdating updating);

  /**
   * @brief Asks for a lookup, unless one was asked for less than `kLookupSoonestSeconds` ago or an install runs.
   * @param now The time in seconds on the server's clock.
   */
  void AskToLook(double now);

  /**
   * @brief Looks on the machine's own, as the Python admin's watch does: at most every `kWatchEverySeconds`, it asks for a lookup (`AskToLook()`) where no list was read yet or the last one read is `kReleasesFreshSeconds` old. The first call looks at once.
   * @param now The time in seconds on the server's clock.
   */
  void Watch(double now);

  /**
   * @brief Asks for an install of the newest release.
   * @param now The time in seconds on the server's clock.
   * @return `true` once the install is asked for, with its record running at its first step; `false` while one is asked for or runs already.
   */
  [[nodiscard]] bool AskToInstall(double now);

  /// @brief Publish the startup result to the polling Cockpit. @param result Trial outcome. @param now Current seconds.
  void ReportTrial(TrialResult result, double now);

  /**
   * @brief Starts a job asked for where the runner is free, or runs it without one, and restarts the machine once a new kernel is in place.
   * @param now The time in seconds on the server's clock.
   */
  void Tick(double now);

  /**
   * @brief The releases the last lookup or install learned of.
   * @return Them, newest first; none before the first answer.
   */
  [[nodiscard]] const std::vector<Release> &Known() const { return m_Known; }

  /**
   * @brief The release that runs.
   * @return The platform's version where `ReadReleaseVersion()` reads it; none otherwise, such as the desktop's `dev`.
   */
  [[nodiscard]] std::optional<ReleaseVersion> Installed() const { return ReadReleaseVersion(m_pPlatform->Version()); }

  /**
   * @brief The text of the release that runs, as the page shows it.
   * @return The platform's version; empty where it names none.
   */
  [[nodiscard]] std::string_view InstalledText() const { return m_pPlatform->Version(); }

  /**
   * @brief Whether a release is newer than the one that runs.
   * @param version Any version.
   * @return `true` where the release that runs is read and @p version is newer.
   */
  [[nodiscard]] bool NewerThanInstalled(const ReleaseVersion &version) const;

  /**
   * @brief The record of the install under way or of the last one.
   * @return It; `nullptr` before the first install was asked for.
   */
  [[nodiscard]] const JobRecord *Record() const { return m_Record.job.empty() ? nullptr : &m_Record; }

private:
  /** @brief A job that hands its work back to the update. */
  class UpdateJob final : public Job {
  public:
    /**
     * @brief A job of the update.
     * @param update The update; it outlives the job.
     * @param install `true` for the install, `false` for the lookup.
     */
    UpdateJob(ReleaseUpdate &update, bool install) : m_pUpdate(&update), m_bInstall(install) {}

    /** @brief Runs the install or the lookup (`ReleaseUpdate::Install()`, `ReleaseUpdate::Look()`). */
    void Work() override;

  private:
    ReleaseUpdate *m_pUpdate;  ///< The update; never null.
    bool m_bInstall;           ///< Whether this is the install.
  };

  /**
   * @brief Restarts the machine into the kernel the install put in place, where the start check passes; otherwise ends the install `kReasonKernelNotStartable`.
   * @param now The time in seconds on the server's clock.
   */
  void Restart(double now);

  /** @brief Asks GitHub for the list of releases and keeps what it holds; the lookup's work. */
  void Look();

  /**
   * @brief Asks GitHub for the list and keeps it.
   * @return `true` once it is read and kept; `false` where it could not be fetched or read, and then what was known stays.
   */
  [[nodiscard]] bool FetchList();

  /** @brief Installs the newest release, as the file's comment says; the install's work. */
  void Install();

  /**
   * @brief The install's first step up to the kernel's digest: the newest release, newer than the one that runs, with this board's kernel, its `SHA256SUMS` and its signature, and its signed list of digests.
   * @param version Where the release's version goes, once it has all three files.
   * @param kernel Where this board's kernel among its files goes, once it has all three; left empty where it lacks one.
   * @param digest Where the digest the signed list names for that kernel goes.
   * @return Why the install goes no further; an empty reason once all three are known.
   */
  [[nodiscard]] JobFailure ChooseRelease(ReleaseVersion &version, ReleaseAsset &kernel, crypto::Sha256Digest &digest);

  /**
   * @brief Downloads this board's kernel through the kernel on its way, and puts it in place where it is whole and has the digest.
   * @param kernel The kernel's file of the release.
   * @param digest The digest the signed list names for it.
   * @return Why it is not in place; an empty reason once it is.
   */
  [[nodiscard]] JobFailure PlaceKernel(const ReleaseAsset &kernel, const crypto::Sha256Digest &digest);

  /**
   * @brief Downloads a small file of a release whole.
   * @param asset The file.
   * @param bytes_max The most bytes it may have.
   * @param out Where its bytes go.
   * @return `true` where it arrived whole, of the size GitHub states; `false` otherwise.
   */
  [[nodiscard]] bool FetchSmall(const ReleaseAsset &asset, std::uint64_t bytes_max, std::vector<std::uint8_t> &out);

  /**
   * @brief A failure that names a value the update keeps until the next failure.
   * @param reason The told reason.
   * @param key The member, `kFailureKeyName` or `kFailureKeyVersion`.
   * @param value Its text.
   * @return The failure, whose value is a view of `m_FailureValue`.
   */
  [[nodiscard]] JobFailure FailureNaming(std::string_view reason, std::string_view key, std::string value);

  /**
   * @brief Starts a job where the runner takes it, or runs it without a runner.
   * @param job The job.
   * @return `true` once it is taken or has run; `false` while the runner runs another.
   */
  [[nodiscard]] bool Start(Job &job);

  /**
   * @brief Writes a line to the log, where there is one.
   * @param line The line.
   */
  void Log(std::string_view line) const;

  /**
   * @brief The transport the fetches go through.
   * @return `ReleaseUpdating::transport`, or a transport that is never ready without one.
   */
  [[nodiscard]] fetch::Transport &Transport();

  Platform *m_pPlatform;                    ///< The machine; never null.
  ReleaseUpdating m_Updating;               ///< What the update stands on; set by the constructor.
  fetch::NoTransport m_NoTransport;         ///< The transport where `m_Updating` has none.
  UpdateJob m_Lookup{*this, false};         ///< The lookup's job.
  UpdateJob m_Install{*this, true};         ///< The install's job.
  std::vector<Release> m_Known{};           ///< What the last answer held, newest first; none at the start.
  JobRecord m_Record{};                     ///< The record of the install under way or of the last one; no job at the start.
  JobStarts m_Starts{};                     ///< The clock the installs' starts are told by.
  std::string m_FailureValue{};             ///< The text the last failure names; empty at the start.
  std::optional<double> m_LookedAt{};       ///< When a lookup or install last asked GitHub, on the server's clock; none at the start.
  std::optional<double> m_ReadAt{};         ///< When GitHub's list was last read, on the server's clock, which `Watch()` measures its age by; none at the start.
  std::optional<double> m_WatchedAt{};      ///< When `Watch()` last saw whether the list has grown old; none at the start.
  double m_dNow = 0.0;                      ///< The time the last `Tick()` was given, which dates what a job records; `0.0` at the start.
  bool m_bLookPending = false;              ///< Whether a lookup is asked for and not started; `false` at the start.
  bool m_bInstallPending = false;           ///< Whether an install is asked for and not started; `false` at the start.
  bool m_bRestartDue = false;               ///< Whether a new kernel is in place and the next `Tick()` restarts into it; `false` at the start.
};

}  // namespace prvsly::admin

#endif  // PRVSLY_INTERFACE_ADMIN_UPDATE_RELEASE_UPDATE_HPP_
