/**
 * @file idle_wait.hpp
 * @brief A core's wait, told to the cores' meters: a wait for an event or for the clock as long as an object lives, and a wait for an interrupt that ends when the interrupt is taken.
 *
 * The admin shows how busy each core is, which is the time it did not spend
 * waiting. A core that waits for an event or for the clock puts an `IdleWait`
 * around the wait. A core that waits for an interrupt calls
 * `AwaitInterrupt()`, which waits with the core's interrupts masked and
 * unmasks them only after the wait has ended, so the time an interrupt's
 * handler takes counts as busy (`CoreMeters::AwaitInterrupt()`). Circle's
 * interrupt entry has no hook where the wait could end: `IRQStub` in
 * `lib/exceptionstub64.S` calls `InterruptHandler()`, which goes straight to
 * `CInterruptSystem::InterruptHandler()` in `lib/interruptgic.cpp`.
 *
 * This file is part of Previously. See LICENSE for licensing details.
 */

#ifndef PRVSLY_BOARDS_RASPBERRY_PI_KERNEL_IDLE_WAIT_HPP_
#define PRVSLY_BOARDS_RASPBERRY_PI_KERNEL_IDLE_WAIT_HPP_

#include "boards/raspberry-pi/circle/clock.hpp"
#include "boards/raspberry-pi/circle/pi_cores.hpp"

#include <circle/synchronize.h>

#include <cstddef>

namespace prvsly {

/** @brief The time a core waits, from the moment this is made to the moment it goes. */
class IdleWait {
public:
  /**
   * @brief The core begins to wait.
   * @param meters The cores' meters; they outlive the wait.
   * @param core The core that waits, which must be the one that makes this.
   */
  IdleWait(PiCoreMeters &meters, std::size_t core) : m_pMeters(&meters), m_Core(core) { meters.BeginIdle(core, ClockNowCount()); }
  IdleWait(const IdleWait &) = delete;
  IdleWait &operator=(const IdleWait &) = delete;
  IdleWait(IdleWait &&) = delete;
  IdleWait &operator=(IdleWait &&) = delete;

  /** @brief The core stops waiting. */
  ~IdleWait() { m_pMeters->EndIdle(m_Core, ClockNowCount()); }

private:
  PiCoreMeters *m_pMeters;  ///< The cores' meters; never null.
  std::size_t m_Core;       ///< The core that waits.
};

/**
 * @brief The calling core waits for an interrupt and then takes it; only the wait is idle time.
 *
 * Masks the core's IRQs (`DisableIRQs()`), waits with `wfi` (`WaitForInterrupt()`), which returns once an IRQ is
 * pending even while it is masked, ends the wait, and unmasks them again (`EnableIRQs()`), where the pending IRQ's
 * handler runs. The IRQs are unmasked afterwards whatever they were before, which is how every core runs here:
 * Circle unmasks them on core 0 as its interrupt system starts and on the others as they start
 * (`CMultiCoreSupport::EntrySecondary()`).
 *
 * @param meters The cores' meters; they outlive the wait.
 * @param core The core that waits, which must be the calling one.
 */
inline void AwaitInterrupt(PiCoreMeters &meters, std::size_t core) {
  meters.AwaitInterrupt(core, ClockNowCount, [] { DisableIRQs(); }, [] { WaitForInterrupt(); }, [] { EnableIRQs(); });
}

}  // namespace prvsly

#endif  // PRVSLY_BOARDS_RASPBERRY_PI_KERNEL_IDLE_WAIT_HPP_
