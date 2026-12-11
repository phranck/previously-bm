/**
 * @file next_shutdown.cpp
 * @brief The Pi's request waiting for the NeXT: see `next_shutdown.hpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#include "core/next/next_shutdown.hpp"

namespace prvsly::next {

void NextShutdown::Ask(PiPower power, double now, PanelAnswer answer) {
  m_Power = power;
  m_fAsked = now;
  m_Answer = answer;
  m_bLapsed = false;
  m_Looked.reset();
  m_Answered.reset();
}

std::optional<PiPower> NextShutdown::SwitchedOff() {
  const std::optional<PiPower> power = m_Power;
  m_Power.reset();
  return power;
}

std::optional<PiPower> NextShutdown::LapsedAt(double now) {
  if (!m_Power || m_bLapsed || now - m_fAsked < kWaitSeconds) {
    return std::nullopt;
  }
  const PiPower lapsed = *m_Power;
  // A lapse ends only the wait of whoever asked, such as the admin's page after `POST /api/reboot`. A restart keeps
  // waiting, because the NeXT's Power panel stays open after the lapse, and whoever answers it later still switches
  // the NeXT off, and then the Pi has to restart. The restart takes this path:
  //   1. `POST /api/reboot` (`kPathReboot` in `interface/admin-frame/machine_routes.cpp`) answers and asks for the
  //      restart.
  //   2. The server acts on it once the answer is out (`Server::Linger()` and `Server::Abandon()` in
  //      `interface/admin-frame/server.cpp`).
  //   3. The Pi's platform asks the emulator (`PiPlatform::Power()` in `boards/raspberry-pi/admin/pi_platform.cpp`).
  //      The Control Board's Restart Previously asks the same way, through `Finish()` in
  //      `interface/f12/front/menu_front.cpp` and `CloseWithSettings()` with `AfterSettings::RestartPi` in
  //      `emulator/previous/machine/next_settings.cpp`.
  //   4. `prvsly_next_request_power()` in `emulator/previous/machine/requests.cpp` keeps the request.
  //   5. `HandleRequests()` takes it up at the emulator's next tick, and `AskNextToSwitchOff()` calls `Ask()` and
  //      presses the NeXT's power key.
  //   6. At each later tick `HandleRequests()` calls this function and logs `kLapsedRestartLine` once.
  //   7. The NeXT switches itself off (`Main_RequestQuit()` in `emulator/previous/machine/previous_run.cpp`).
  //   8. `RunPrevious()` calls `FinishShutdown()`, whose `SwitchedOff()` gives the restart that still waits, and
  //      `Power()` restarts the Pi.
  // The NeXT's start with the Control Board's settings keeps waiting the same way: NeXTSTEP can take longer than the wait
  // to shut down, and once it has, the NeXT starts with the settings the menu said it would restart for, rather than
  // standing switched off. Switching the Pi off is still dropped by the lapse, so a NeXT used on doesn't switch the
  // Pi off much later.
  m_bLapsed = true;
  if (lapsed == PiPower::Off) {
    m_Power.reset();
  }
  return lapsed;
}

bool NextShutdown::PanelLookDue(double now) {
  if (!m_Power || m_Answer != PanelAnswer::Requests || (m_Looked && now - *m_Looked < kPanelLookSeconds) ||
      (m_Answered && now - *m_Answered < kPanelAnswerGapSeconds)) {
    return false;
  }
  m_Looked = now;
  return true;
}

void NextShutdown::PanelAnswered(double now) { m_Answered = now; }

}  // namespace prvsly::next
