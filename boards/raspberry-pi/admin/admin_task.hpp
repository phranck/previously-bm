/**
 * @file admin_task.hpp
 * @brief The Circle task that runs the HTTP admin.
 *
 * Circle's scheduler runs the task while the emulator's core waits, once a
 * frame and in every wait, so the task does a little work and sleeps between
 * its steps. While a request arrives or a piece of an answer waits the task asks core 0's loop to go on
 * with the next round of tasks without waiting for an interrupt for a short
 * while (`NoteTraffic()`), because over Wi-Fi each hand-over of a frame between
 * tasks would otherwise wait for the next 10 ms tick.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_ADMIN_TASK_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_ADMIN_TASK_HPP_

#include "boards/raspberry-pi/circle/headers.hpp"
#include "boards/raspberry-pi/circle/pi_cores.hpp"
#include "interface/admin-access/sessions.hpp"

#include <circle/sched/task.h>

class Pi4Sound;

namespace prvsly {

/// The task's stack: `0x10000` bytes, 64 KiB. A request is answered in buffers inside the connection, so the stack holds only the calls.
inline constexpr unsigned kAdminTaskStackBytes = 0x10000;

/// How long the task sleeps between its steps while no piece of an answer waits and no client's bytes arrive: `5` ms. A shorter sleep answers sooner and a longer one leaves more of the core to the emulator; the emulator's frames come at 60 a second, so the scheduler gives the task a turn about every 16 ms anyway.
inline constexpr unsigned kAdminStepMilliseconds = 5;

/// How long the task sleeps while it waits for the network's address: `1` second.
inline constexpr unsigned kAdminNetworkWaitSeconds = 1;

/// How often the task asks the admin for its claim code and puts it where the Pi shows it (`PublishClaimCode()`): every `1.0` second, since asking reads the password file.
inline constexpr double kClaimCodeLookSeconds = 1.0;

/** @brief Runs the admin: waits for the network, listens, and serves until the Pi stops. */
class AdminTask final : public CTask {
public:
  /**
   * @brief A task that registers itself with the scheduler, which runs it later.
   * @param network Circle's network; it outlives the task.
   * @param meters What the cores keep of the time they wait; they outlive the task.
   * @param sound The Pi's sound, whose output playing the status tells; it outlives the task.
   * @param starts_read The count of starts the kernel read as it started the admin (`ReadAdminStarts()`).
   * @param kept The sessions the last restart kept (`TakeKeptSessions()`), which the admin signs in again once it listens.
   */
  AdminTask(CNetSubSystem &network, const PiCoreMeters &meters, Pi4Sound &sound, unsigned starts_read, const admin::KeptSessions &kept);

  /**
   * @brief The task's work: waits until the network has its address, makes the admin, listens on the first of `kAdminPorts` that takes it, and steps the admin for ever: every `kAdminStepMilliseconds`, or after a yield to the other tasks while the next piece of an answer waits (`PiAdmin::Sending()`) or a client's bytes arrive (`PiAdmin::Receiving()`).
   *
   * Once it listens, it takes the Control Board's requests for a new password
   * (`admin::PublishPasswordRequestAvailability()`) and changes the password
   * for one waiting request before each step (`PiAdmin::SetPassword()`), in
   * this task, so the password and the sessions never leave it. The sessions
   * the last restart kept are signed in again before the first step
   * (`PiAdmin::RestoreSessions()`), so a browser signed in before the restart
   * needs no sign-in after it.
   *
   * At every step it tells the admin's spans the time (`PiAdmin::ProofStep()`),
   * so the count of starts goes back to `admin::kStartsAfterProof` once the
   * admin has run `admin::kProofSeconds`, and again once its first request has
   * (`admin::StartProof`). It returns, with the reason logged, if neither port
   * can be listened on.
   */
  void Run() override;

private:
  CNetSubSystem *m_pNetwork;      ///< Circle's network, from the constructor; never null.
  const PiCoreMeters *m_pMeters;  ///< What the cores keep of the time they wait, from the constructor; never null.
  Pi4Sound *m_pSound = nullptr;   ///< The Pi's sound, from the constructor; `nullptr` only before the constructor sets it.
  unsigned m_nStartsRead = 0;     ///< The count of starts read at this start, from the constructor; `0` only before the constructor sets it.
  admin::KeptSessions m_Kept{};   ///< The sessions the last restart kept, from the constructor; none only before the constructor sets them.
};

/// The task's stack while the admin is left off: `0x4000` bytes, 16 KiB, for a sleep and one write of the counter file.
inline constexpr unsigned kAdminOffTaskStackBytes = 0x4000;

/** @brief Runs at a boot whose admin the start counter left off, so the admin is never off for good. */
class AdminOffTask final : public CTask {
public:
  /** @brief A task that registers itself with the scheduler, which runs it later. */
  AdminOffTask();

  /**
   * @brief Waits until the Pi has run `admin::kProofSeconds` at this boot (`admin::OffBootProven()`), then clears the counter (`admin::ResetAdminStarts()`), so the next boot starts the admin again, and ends.
   *
   * A test build then restarts the Pi as the admin's `POST /api/reboot`
   * does, the NeXT asked to switch itself off first
   * (`prvsly_next_request_power()`), since a test Pi has nobody at it to
   * restart it and its admin is the only way in. A release leaves the Pi
   * running until somebody restarts it.
   */
  void Run() override;
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_ADMIN_ADMIN_TASK_HPP_
