/**
 * @file admin_task.cpp
 * @brief The Circle task that runs the HTTP admin: see `admin_task.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "boards/raspberry-pi/admin/admin_task.hpp"

#include "boards/raspberry-pi/admin/admin_start.hpp"
#include "boards/raspberry-pi/admin/log_source.hpp"
#include "boards/raspberry-pi/admin/pi_admin.hpp"
#include "boards/raspberry-pi/admin/shown_claim_code.hpp"
#include "boards/raspberry-pi/admin/shown_port.hpp"
#include "boards/raspberry-pi/admin/starts_file.hpp"
#include "boards/raspberry-pi/circle/clock.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "interface/admin-access/password_request.hpp"
#include "interface/admin-frame/listen_ports.hpp"
#include "interface/admin-frame/start_guard.hpp"

#include <circle/sched/scheduler.h>

#include <cstdint>
#include <memory>
#include <new>
#include <optional>
#include <string_view>

namespace prvsly {

AdminTask::AdminTask(CNetSubSystem &network, const PiCoreMeters &meters, Pi4Sound &sound)
    : CTask(kAdminTaskStackBytes), m_pNetwork(&network), m_pMeters(&meters), m_pSound(&sound) {
  SetName("admin");
}

void AdminTask::Run() {
  while (!m_pNetwork->IsRunning()) {
    CScheduler::Get()->Sleep(kAdminNetworkWaitSeconds);
  }
  const std::unique_ptr<PiAdmin> machine{new (std::nothrow) PiAdmin(*m_pNetwork, *m_pMeters, *m_pSound)};
  if (!machine) {
    LogLine(kAdminLogSource, LogError) << "No memory for the HTTP admin";
    return;
  }
  const std::optional<std::uint16_t> port = admin::ListenOnFirst(kAdminPorts, [&machine](std::uint16_t candidate) { return machine->Listen(candidate); });
  if (!port) {
    LogLine(kAdminLogSource, LogError) << "Cannot listen on port " << kAdminPort << " or " << kAdminFallbackPort;
    return;
  }
  LogLine(kAdminLogSource, LogNotice) << "HTTP admin listening on port " << *port;
  PublishAdminPort(*port);
  // The F12 menu's new passwords are taken from here on, and only here, since this task owns the password and the sessions.
  admin::ResetPasswordRequests();
  admin::PublishPasswordRequestAvailability(true);

  const ClockTicks started = ClockNow();
  bool proven = false;
  PublishClaimCode(machine->ClaimCode());
  double code_published = Seconds(started);
  for (;;) {
    admin::RunPasswordRequest([](std::string_view typed, void *context) { return static_cast<PiAdmin *>(context)->SetPassword(typed); },
                              machine.get());
    const ClockTicks now = ClockNow();
    machine->Step(Seconds(now));
    if (Seconds(now) - code_published >= kClaimCodeLookSeconds) {
      // The code goes once the admin has a password, whether its claim or the card gave it one.
      PublishClaimCode(machine->ClaimCode());
      code_published = Seconds(now);
    }
    if (!proven && admin::ProofReached(machine->Handled(), Seconds(now - started))) {
      // Once, whether or not the write works: a count that stays is only what a restart leaves anyway.
      proven = true;
      CardStartsFile starts_file;
      if (!admin::ResetAdminStarts(starts_file)) {
        LogLine(kAdminLogSource, LogWarning) << "Cannot reset the count of starts";
      }
    }
    if (machine->Sending() || machine->Receiving()) {
      // A step sends one piece of a large body and reads what has arrived of one, so the next step comes as soon as the other tasks have had their turn: a pause after every step would slow the body by that pause times its steps.
      CScheduler::Get()->Yield();
    } else {
      CScheduler::Get()->MsSleep(kAdminStepMilliseconds);
    }
  }
}

AdminOffTask::AdminOffTask() : CTask(kAdminOffTaskStackBytes) { SetName("admin-off"); }

void AdminOffTask::Run() {
  const ClockTicks started = ClockNow();
  while (!admin::OffBootProven(Seconds(ClockNow() - started))) {
    CScheduler::Get()->Sleep(kAdminNetworkWaitSeconds);
  }
  CardStartsFile starts_file;
  if (admin::ResetAdminStarts(starts_file)) {
    LogLine(kAdminLogSource, LogNotice) << "The Pi ran " << static_cast<unsigned>(admin::kProofSeconds) << " s with the admin off: it starts again at the next boot";
  } else {
    LogLine(kAdminLogSource, LogWarning) << "Cannot reset the count of starts";
  }
}

}  // namespace prvsly
