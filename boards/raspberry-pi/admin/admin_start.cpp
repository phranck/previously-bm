/**
 * @file admin_start.cpp
 * @brief Starts the HTTP admin: see `admin_start.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/admin_start.hpp"

#include "boards/raspberry-pi/admin/admin_task.hpp"
#include "boards/raspberry-pi/admin/card_kernel_store.hpp"
#include "boards/raspberry-pi/admin/kept_sessions_file.hpp"
#include "boards/raspberry-pi/admin/log_source.hpp"
#include "boards/raspberry-pi/admin/starts_file.hpp"
#include "boards/raspberry-pi/circle/pi_cores.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "boards/raspberry-pi/network/link.hpp"
#include "boards/raspberry-pi/settings/card_settings.hpp"
#include "core/settings/settings.h"
#include "interface/admin-frame/start_guard.hpp"

#include <new>

namespace prvsly {

void StartAdminServer(CardSettings &settings, const PiCoreMeters &meters, Pi4Sound &sound) {
  LogKernelPlace();
  // Taken at every start, whether the admin runs or not, so the file never outlives the start after the restart that wrote it.
  const admin::KeptSessions kept = TakeKeptSessions();
  const bool wanted = settings.On(PRVSLY_SETTING_ADMIN, PRVSLY_SETTING_ADMIN_DEFAULT) ||
                      settings.On(PRVSLY_SETTING_UTCP, PRVSLY_SETTING_UTCP_DEFAULT);
  if (!wanted) {
    return;
  }
  CNetSubSystem *network = NetworkStack();
  if (network == nullptr) {
    LogLine(kAdminLogSource, LogNotice) << "No network chosen, no HTTP admin";
    return;
  }
  const unsigned starts = ReadAdminStarts();
  if (!admin::StartAdmin(wanted, starts)) {
    LogLine(kAdminLogSource, LogWarning) << "Left off after " << starts << " starts that did not last; it starts again at the next boot once this one has run "
                                         << static_cast<unsigned>(admin::kProofSeconds) << " s";
    // Lives until it has cleared the count; the scheduler owns it, as the admin's task.
    static AdminOffTask *off = nullptr;
    off = new (std::nothrow) AdminOffTask;  // NOLINT(cppcoreguidelines-owning-memory): the scheduler owns the task from its constructor on
    if (off == nullptr) {
      LogLine(kAdminLogSource, LogError) << "Cannot start the task that clears the count of starts";
    }
    return;
  }
  // The start is counted before the admin begins, so a start that takes the Pi down is counted too.
  if (!WriteAdminStarts(admin::StartsAfterStart(starts))) {
    LogLine(kAdminLogSource, LogError) << "Cannot write " << PRVSLY_ADMIN_STARTS_FILE << ", no HTTP admin";
    return;
  }
  // The task registers itself with Circle's scheduler and lives until the Pi goes down; this pointer is the scheduler's owner-by-proxy and keeps the task reachable.
  static AdminTask *task = nullptr;
  task = new (std::nothrow) AdminTask(*network, meters, sound, starts, kept);  // NOLINT(cppcoreguidelines-owning-memory): the scheduler owns the task from its constructor on
  if (task == nullptr) {
    LogLine(kAdminLogSource, LogError) << "Cannot start the HTTP admin's task";
  }
}

}  // namespace prvsly
