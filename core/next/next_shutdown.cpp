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
  //   1. `POST /api/reboot` answers and asks for the restart (`interface/admin-frame/machine_routes.cpp:33`).
  //   2. The server restarts the machine once the answer is out (`Server::Linger()` and `Server::Abandon()`,
  //      `interface/admin-frame/server.cpp:65`, `:110`).
  //   3. The Pi's platform asks the emulator (`boards/raspberry-pi/admin/pi_platform.cpp:55`). The
  //      F12 menu's Restart Previously asks the same way (`Finish()` in `interface/f12/front/menu_front.cpp`).
  //   4. `prvsly_next_request_power()` keeps the request (`emulator/previous/machine/requests.cpp:254`).
  //   5. `HandleRequests()` takes it up at the emulator's next tick, calls `Ask()` and presses the NeXT's power key
  //      (`requests.cpp:240`).
  //   6. At each later tick it calls this function and logs `kLapsedRestartLine` once (`requests.cpp:221`).
  //   7. The NeXT switches itself off (`Main_RequestQuit()`, `emulator/previous/machine/previous_run.cpp:366`).
  //   8. The run calls `FinishShutdown()` (`previous_run.cpp:244`), whose `SwitchedOff()` gives the restart that still
  //      waits, and the Pi restarts (`requests.cpp:245`).
  // The NeXT's start with the F12 menu's settings keeps waiting the same way: NeXTSTEP can take longer than the wait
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
