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
#include "boards/raspberry-pi/circle/prompt_rounds.hpp"
#include "boards/raspberry-pi/log/log.hpp"
#include "interface/admin-access/password_request.hpp"
#include "interface/admin-frame/listen_ports.hpp"
#include "interface/admin-frame/start_guard.hpp"
#include "prvsly_test_api.h"

#if PRVSLY_TEST_API
#include "emulator/previous/machine/next_machine.h"
#endif

#include <circle/sched/scheduler.h>

#include <cstdint>
#include <memory>
#include <new>
#include <optional>
#include <string_view>

namespace prvsly {

namespace {

/**
 * @brief Logs a span of the admin that ended (`admin::StartProof::Step()`), and nothing at a step where none did.
 * @param step What the step did.
 */
void LogSpanStep(admin::SpanStep step) {
  const unsigned seconds = static_cast<unsigned>(admin::kProofSeconds);
  switch (step) {
    case admin::SpanStep::kNothing:
      break;
    case admin::SpanStep::kStartProven:
      LogLine(kAdminLogSource, LogNotice) << "The admin ran " << seconds << " s: this start no longer counts";
      break;
    case admin::SpanStep::kRequestProven:
      LogLine(kAdminLogSource, LogNotice) << "The admin ran " << seconds << " s after its first request: the count of starts is none";
      break;
    case admin::SpanStep::kCountNotWritten:
      LogLine(kAdminLogSource, LogWarning) << "Cannot reset the count of starts";
      break;
  }
}

}  // namespace

AdminTask::AdminTask(CNetSubSystem &network, const PiCoreMeters &meters, Pi4Sound &sound, unsigned starts_read, const admin::KeptSessions &kept)
    : CTask(kAdminTaskStackBytes), m_pNetwork(&network), m_pMeters(&meters), m_pSound(&sound), m_nStartsRead(starts_read), m_Kept(kept) {
  SetName("admin");
}

void AdminTask::Run() {
  while (!m_pNetwork->IsRunning()) {
    CScheduler::Get()->Sleep(kAdminNetworkWaitSeconds);
  }
  const std::unique_ptr<PiAdmin> machine{new (std::nothrow) PiAdmin(*m_pNetwork, *m_pMeters, *m_pSound, m_nStartsRead)};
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
  machine->RestoreSessions(m_Kept, Seconds(ClockNow()));
  PublishAdminPort(*port);
  // The Control Board's new passwords are taken from here on, and only here, since this task owns the password and the sessions.
  admin::ResetPasswordRequests();
  admin::PublishPasswordRequestAvailability(true);

  const ClockTicks started = ClockNow();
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
    LogSpanStep(machine->ProofStep(Seconds(now - started)));
    if (machine->Sending() || machine->Receiving()) {
      // A request arrived or the next piece of an answer waits, so frames are on the way, which cross several tasks: core 0's loop must not wait for a tick between rounds for a while.
      NoteTraffic(ClockNowCount());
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
  if (!admin::ResetAdminStarts(starts_file)) {
    LogLine(kAdminLogSource, LogWarning) << "Cannot reset the count of starts";
    return;
  }
  LogLine(kAdminLogSource, LogNotice) << "The Pi ran " << static_cast<unsigned>(admin::kProofSeconds) << " s with the admin off: it starts again at the next boot";
#if PRVSLY_TEST_API
  LogLine(kAdminLogSource, LogNotice) << "A test build restarts the Pi, so its admin answers again";
  prvsly_next_request_power(PRVSLY_POWER_RESTART);
#endif
}

}  // namespace prvsly
