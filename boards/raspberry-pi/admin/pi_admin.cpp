/**
 * @file pi_admin.cpp
 * @brief The admin on the Pi: see `pi_admin.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/pi_admin.hpp"

#include "boards/raspberry-pi/admin/kept_sessions_file.hpp"
#include "boards/raspberry-pi/admin/log_source.hpp"
#include "boards/raspberry-pi/admin/shown_claim_code.hpp"
#include "boards/raspberry-pi/admin/shown_first_start.hpp"
#include "boards/raspberry-pi/circle/prompt_rounds.hpp"
#include "boards/raspberry-pi/circle/clock.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "boards/raspberry-pi/storage/card.hpp"
#include "interface/admin-access/password_change.hpp"
#include "interface/admin-files/built_files.hpp"

#include <circle/netdevice.h>
#include <circle/sched/scheduler.h>

#include <new>

namespace prvsly {

namespace {

/// What the hash, the writing of a picture of the screen and the unpacking of a fetched system call now and then: lets Circle's other tasks and the emulator run, since each takes a good part of a second or more.
void YieldToTasks() { CScheduler::Get()->Yield(); }

/// What the unpacking of a fetched system calls between two of its steps: a turn for the other tasks with core 0's rounds held, so the next step does not wait for the timer's next interrupt (`YieldHoldingRounds()`).
void YieldBetweenUnpackSteps() { YieldHoldingRounds(YieldToTasks); }

/**
 * @brief The Pi's steady clock, which times the unpacking of a fetched system.
 * @return Its time in seconds since boot.
 */
double SteadySeconds() { return Seconds(ClockNow()); }

/**
 * @brief Whether an Ethernet cable is plugged in.
 * @return `true` while the Pi's Ethernet device says its link is up; `false` without one, as while the Pi uses Wi-Fi.
 */
bool EthernetCablePlugged() {
  CNetDevice *device = CNetDevice::GetNetDevice(NetDeviceTypeEthernet);
  return device != nullptr && device->IsLinkUp();
}

}  // namespace

PiAdmin::PiAdmin(CNetSubSystem &network, const PiCoreMeters &meters, Pi4Sound &sound, unsigned starts_read)
    : m_pNetwork(&network),
      m_Password(m_File, m_Workspace.Bytes(), YieldToTasks),
      m_Files(admin::BuiltFiles()),
      m_FolderParts{&m_Disks},
      m_pLookups(new (std::nothrow) JobTask(kLookupTaskName)),    // NOLINT(cppcoreguidelines-owning-memory): the scheduler owns the task from its constructor on
      m_pDownloads(new (std::nothrow) JobTask(kDownloadTaskName)),  // NOLINT(cppcoreguidelines-owning-memory): the scheduler owns the task from its constructor on
      m_Software(m_SoftwareStore, m_DiscStore, &m_Disks,
                 {.lookup_transport = &m_LookupTransport, .download_transport = &m_DownloadTransport, .lookup_runner = m_pLookups, .download_runner = m_pDownloads, .log = &m_Log}),
      m_AfterParts{&m_Software},
      m_Configuration(m_MachineStore, m_FolderParts, &m_Disks, m_AfterParts),
      m_StatusParts{&m_EmulatorRoutes, &m_Configuration, &m_Capabilities},
      m_Machine(m_Platform, m_StatusParts),
      m_pJobs(new (std::nothrow) JobTask(kJobTaskName)),  // NOLINT(cppcoreguidelines-owning-memory): the scheduler owns the task from its constructor on
      m_EmulatorRoutes(m_Emulator, m_Pictures, m_Machine, YieldToTasks, m_pJobs),
      m_Board(meters, sound),
      m_Pi(m_Platform, m_Board),
      m_Activity(m_Platform, m_Board),
      m_pSystemFetches(new (std::nothrow) JobTask(kSystemFetchTaskName)),  // NOLINT(cppcoreguidelines-owning-memory): the scheduler owns the task from its constructor on
      m_SystemFetch(m_DiskStore, {.transport = &m_SystemTransport, .runner = m_pSystemFetches, .log = &m_Log, .smallest_disk_bytes = admin::kSmallestDiskBytes, .clock = SteadySeconds, .yield = YieldBetweenUnpackSteps}),
      m_Disks(m_DiskStore, m_Platform, m_Machine, m_Capabilities, &m_SystemFetch),
      m_FirstStart(PublishedFirstStartSystem()),
      m_Listed(m_ListedStore),
      m_DimensionRom(m_ListedStore, m_RomBodies),
      m_Kernel(m_KernelBlocks),
      m_pUpdates(new (std::nothrow) JobTask(kUpdateTaskName)),  // NOLINT(cppcoreguidelines-owning-memory): the scheduler owns the task from its constructor on
      m_Update(m_Platform, {.transport = &m_UpdateTransport,
                            .runner = m_pUpdates,
                            .signature = &m_ReleaseSignature,
                            .kernel = &m_KernelBlocks,
                            .start_check = &m_KernelStore,
                            .log = &m_Log,
                            .kernel_name = kBoardKernelName}),
      m_Catalog(m_Frame),
      m_System(m_Platform, m_Emulator),
      m_Terminal(m_TerminalLink, m_Sessions, m_Log),
#if PRVSLY_TEST_API
      m_Test(PublishedClaimCode, KeepAdminStartsAtNextReset, m_DiscStore, m_DiskStore, kCardPasswordPath),
#endif
#if PRVSLY_TEST_API
      m_RouteSets{&m_Files, &m_Machine, &m_Configuration, &m_Software, &m_EmulatorRoutes, &m_Pi, &m_Activity, &m_Disks, &m_Listed, &m_DimensionRom, &m_Kernel, &m_Update, &m_Catalog, &m_System, &m_Terminal, &m_Test.Routes()},
#else
      m_RouteSets{&m_Files, &m_Machine, &m_Configuration, &m_Software, &m_EmulatorRoutes, &m_Pi, &m_Activity, &m_Disks, &m_Listed, &m_DimensionRom, &m_Kernel, &m_Update, &m_Catalog, &m_System, &m_Terminal},
#endif
      m_Capabilities(m_RouteSets),
      m_Proof(m_StartsFile, starts_read),
      m_Frame(m_Platform, m_Workspace.Bytes().empty() ? nullptr : &m_Password, m_Sessions, m_Attempts, m_RouteSets, &m_KernelStore, &m_Proof),
      m_Listener(network),
      m_Server(m_Frame, m_Log, m_Listener) {
  if (!HasPassword()) {
    LogLine(kAdminLogSource, LogWarning) << "No memory for the password hash: nobody can sign in or set a password";
  }
  if (m_pJobs == nullptr) {
    LogLine(kAdminLogSource, LogWarning) << "No memory for the task of the long jobs: a stop or a restart holds every other request until it ends";
  }
  if (m_pLookups == nullptr || m_pDownloads == nullptr) {
    LogLine(kAdminLogSource, LogWarning) << "No memory for the tasks of the software lookups and downloads: each holds every other request until it ends";
  }
  if (m_pUpdates == nullptr) {
    LogLine(kAdminLogSource, LogWarning) << "No memory for the task of the update: a lookup or an install of a release holds every other request until it ends";
  }
  if (m_pSystemFetches == nullptr) {
    LogLine(kAdminLogSource, LogWarning) << "No memory for the task of the system fetches: a fetch holds every other request until its archive is on the card";
  }
}

void PiAdmin::RestoreSessions(const admin::KeptSessions &kept, double now) { m_Sessions.Restore(kept, now); }

void PiAdmin::Step(double now) {
  m_Server.Accept(now);
  m_Server.Serve(now);
  // Only this task touches the sessions, so it publishes them for the emulator's core, which keeps them as it restarts the Pi.
  const admin::KeptSessions kept = m_Sessions.Kept();
  if (kept != m_Published) {
    PublishAdminSessions(kept);
    m_Published = kept;
  }
  StepFirstStart(now);
}

void PiAdmin::StepFirstStart(double now) {
  const admin::KnownSystem *system = m_FirstStart.System();
  if (system == nullptr) {
    return;
  }
  if (TakeFirstStartRetry()) {
    m_FirstStart.Retry();
  }
  PublishFirstStartCable(EthernetCablePlugged());
  const admin::FirstStartPhase before = m_FirstStart.State().phase;
  // A fetch needs the clock set and the trusted certificates loaded as well as an address, so the first start waits for all three.
  m_FirstStart.Step(m_SystemTransport.Ready(), m_Disks, now);
  const admin::FirstStartState &state = m_FirstStart.State();
  if (state.phase != before) {
    LogLine(kAdminLogSource, state.phase == admin::FirstStartPhase::kFailed ? LogWarning : LogNotice)
        << "First start of " << system->identifier << ": phase " << static_cast<unsigned>(state.phase) << ' ' << state.reason;
  }
  // The disk is on the card, so the next start is an ordinary one.
  if (state.phase == admin::FirstStartPhase::kDone && before != admin::FirstStartPhase::kDone) {
    static_cast<void>(card::Remove(admin::kFirstSystemFile));
  }
  PublishFirstStart(system, state);
}

bool PiAdmin::SetPassword(std::string_view typed) {
  // `m_Password` is used only with the hash's working memory, as the frame is given none without it.
  return HasPassword() && admin::ChangePassword(m_Password, m_Sessions, m_Platform, typed);
}

}  // namespace prvsly
