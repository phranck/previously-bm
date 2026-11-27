/**
 * @file workers.hpp
 * @brief The Pi's work queue: the jobs every core but the emulator's runs,
 *        and the event that wakes the cores waiting for one.
 *
 * Circle starts `CORES` cores. Core 1 runs the emulator, and every other core
 * is a worker that takes jobs from one queue (`core/concurrency/work_queue.hpp`):
 * cores 2 and 3 wait for an event with `wfe` between jobs, and core 0, which
 * takes every interrupt, runs what is queued each time it wakes for one
 * (`Kernel::Run()` and `EmulatorCores::Run()` in
 * `boards/raspberry-pi/kernel/pi_kernel.cpp`). Core 2 leaves the queue to the
 * others for as long as it runs the spare core's function (`kSpareCore` in
 * `pi_cores.hpp`), and core 3 for as long as it runs core 0's card call
 * (`kCardCore`, `card_core_call.hpp`). A post sends the cores' event once its job is in the queue
 * (`WakeWaitingCores()` in `core_event.hpp`), so a core that found the queue
 * empty just before either wakes at once or finds the job. Core 0 waits for
 * interrupts and not for events, so a post wakes cores 2 and 3, and core 0
 * picks a job up at its next interrupt at the latest.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_WORKERS_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_WORKERS_HPP_

#include "boards/raspberry-pi/circle/core_event.hpp"
#include "core/concurrency/work_queue.hpp"

#include <cstddef>

namespace prvsly {

/// The places of the Pi's work queue: `8`, a power of two, so it holds eight
/// jobs. A job is in it once at most, and the Pi has one so far, the sound's
/// (`Pi4Sound` in `boards/raspberry-pi/sound/sound_output.hpp`); a ninth job
/// would be refused.
inline constexpr std::size_t kWorkPlaces = 8;

/** @brief The work queue the worker cores take from, and the event that wakes them. */
class Workers {
public:
  /**
   * @brief Asks for a job to run, and wakes the cores that wait for one; any core.
   * @param job The job; it outlives the kernel.
   * @return `true` once the job will run on a worker; `false` if the queue
   *         holds `kWorkPlaces` jobs already, and then the job stays idle.
   */
  bool Post(Job &job) {
    const bool posted = m_Queue.Post(job);
    WakeWaitingCores();
    return posted;
  }

  /** @brief Runs the jobs, oldest first, until none is queued; a worker core. */
  void RunAll() {
    while (m_Queue.RunOne()) {
    }
  }

private:
  WorkQueue<kWorkPlaces> m_Queue;  ///< The jobs; empty at the start.
};

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_CIRCLE_WORKERS_HPP_
